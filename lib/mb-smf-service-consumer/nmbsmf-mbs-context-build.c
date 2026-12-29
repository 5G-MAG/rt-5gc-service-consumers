/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * Requests of the MBS session contexts of the Nmbsmf_MBSSession API: ContextUpdate, ContextStatusSubscribe,
 * ContextStatusUnSubscribe.
 */
#include <stdint.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/context_status_event.h"
#include "openapi/model/context_status_subscribe_req_data.h"
#include "openapi/model/context_status_subscription.h"
#include "openapi/model/patch_item.h"

#include "json-patch.h"
#include "binding-indication.h"
#include "priv_mbs-context.h"

#include "nmbsmf-mbs-context-build.h"

/* The resource of the contexts below /mbs-sessions: TS 29.532 clause 6.2.3.1 has it as "contexts" */
#define MBS_CONTEXT_RESOURCE_CONTEXTS "contexts"

/* The Type of the F-TEID information element and the Interface Type for the GTP-U interface of the UPF at N19mb */
#define F_TEID_IE_TYPE 87
#define F_TEID_INTERFACE_TYPE_N19MB 41

static void __fill_header(ogs_sbi_message_t *msg, const char *method)
{
    memset(msg, 0, sizeof(*msg));
    msg->h.method = (char*)method;
    msg->h.service.name = (char*)OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION;
    msg->h.api.version = (char*)OGS_SBI_API_V1;
    msg->h.resource.component[0] = (char*)OGS_SBI_RESOURCE_NAME_MBS_SESSIONS;
    msg->h.resource.component[1] = (char*)MBS_CONTEXT_RESOURCE_CONTEXTS;
}

/* The body of a request is JSON that this builds itself, as there is no model for it in the message structure. */
static ogs_sbi_request_t *__build_json_request(ogs_sbi_message_t *msg, cJSON *json)
{
    char *body = json ? cJSON_PrintUnformatted(json) : NULL;
    if (json) cJSON_Delete(json);

    ogs_sbi_request_t *req = ogs_sbi_build_request(msg);
    if (!req) {
        if (body) cJSON_free(body);
        return NULL;
    }

    if (body) {
        req->http.content = ogs_strdup(body);
        req->http.content_length = strlen(body);
        ogs_sbi_header_set(req->http.headers, OGS_SBI_CONTENT_TYPE, OGS_SBI_CONTENT_JSON_TYPE);
        cJSON_free(body);
    }
    return req;
}

static OpenAPI_context_status_event_type_e __event_type(uint32_t bit)
{
    switch (bit) {
    case MBS_CONTEXT_EVENT_QOS_INFO: return OpenAPI_context_status_event_type_QOS_INFO;
    case MBS_CONTEXT_EVENT_STATUS_INFO: return OpenAPI_context_status_event_type_STATUS_INFO;
    case MBS_CONTEXT_EVENT_SERVICE_AREA_INFO: return OpenAPI_context_status_event_type_SERVICE_AREA_INFO;
    case MBS_CONTEXT_EVENT_SESSION_RELEASE: return OpenAPI_context_status_event_type_SESSION_RELEASE;
    case MBS_CONTEXT_EVENT_MULT_TRANS_ADD_CHANGE: return OpenAPI_context_status_event_type_MULT_TRANS_ADD_CHANGE;
    case MBS_CONTEXT_EVENT_SECURITY_INFO: return OpenAPI_context_status_event_type_SECURITY_INFO;
    }
    return OpenAPI_context_status_event_type_NULL;
}

/* One ContextStatusEvent for each event of the set: how it is reported, and whether the status is wanted at once */
static OpenAPI_list_t *__make_event_list(uint32_t events, uint32_t one_time_events, uint32_t immediate_report_events)
{
    static const uint32_t all[] = {
        MBS_CONTEXT_EVENT_QOS_INFO, MBS_CONTEXT_EVENT_STATUS_INFO, MBS_CONTEXT_EVENT_SERVICE_AREA_INFO,
        MBS_CONTEXT_EVENT_SESSION_RELEASE, MBS_CONTEXT_EVENT_MULT_TRANS_ADD_CHANGE, MBS_CONTEXT_EVENT_SECURITY_INFO
    };
    OpenAPI_list_t *list = OpenAPI_list_create();
    size_t i;

    for (i = 0; i < sizeof(all)/sizeof(all[0]); i++) {
        if (!(events & all[i])) continue;
        bool immediate = (immediate_report_events & all[i]) != 0;
        OpenAPI_list_add(list, OpenAPI_context_status_event_create(__event_type(all[i]), immediate, immediate,
                                (one_time_events & all[i]) ? OpenAPI_reporting_mode_ONE_TIME
                                                           : OpenAPI_reporting_mode_CONTINUOUS));
    }
    return list;
}

/* The DL GTP-U F-TEID of the UPF from its octet 1, base64 encoded, with the interface type N19mb; NULL if it cannot be made
 * Basis: 3GPP TS 29.274 V19.6.0, clause 8.22. */
static char *__dl_tunnel_info(uint32_t teid, const struct in_addr *ipv4, const struct in6_addr *ipv6)
{
    uint8_t ie[4 + 1 + 4 + 4 + 16];
    size_t len = 0;
    size_t n;

    if (!ipv4 && !ipv6) return NULL;

    ie[len++] = F_TEID_IE_TYPE;
    ie[len++] = 0; /* the length, set below */
    ie[len++] = 0;
    ie[len++] = 0; /* spare and instance 0 */
    ie[len++] = (ipv4 ? 0x80 : 0) | (ipv6 ? 0x40 : 0) | F_TEID_INTERFACE_TYPE_N19MB;
    ie[len++] = (teid >> 24) & 0xff;
    ie[len++] = (teid >> 16) & 0xff;
    ie[len++] = (teid >> 8) & 0xff;
    ie[len++] = teid & 0xff;
    if (ipv4) {
        memcpy(ie + len, &ipv4->s_addr, 4);
        len += 4;
    }
    if (ipv6) {
        memcpy(ie + len, ipv6->s6_addr, 16);
        len += 16;
    }
    n = len - 4; /* the length leaves out the first four octets */
    ie[1] = (n >> 8) & 0xff;
    ie[2] = n & 0xff;

    int size = ogs_base64_encoded_size(len);
    char *out = ogs_calloc(1, size + 1);
    if (ogs_base64_encode_from_buffer(out, size, ie, len) <= 0) {
        ogs_free(out);
        return NULL;
    }
    return out;
}

const char *_nmbsmf_mbs_context_nf_instance_id(void)
{
    if (!ogs_sbi_self() || !ogs_sbi_self()->nf_instance) return NULL;
    return NF_INSTANCE_ID(ogs_sbi_self()->nf_instance);
}

ogs_sbi_request_t *_nmbsmf_mbs_context_build_update(void *context, void *data)
{
    _priv_mbs_context_t *ctx = (_priv_mbs_context_t*)context;
    const _priv_mbs_context_update_params_t *params = (const _priv_mbs_context_update_params_t*)data;
    ogs_sbi_message_t msg;

    __fill_header(&msg, OGS_SBI_HTTP_METHOD_POST);
    msg.h.resource.component[2] = (char*)OGS_SBI_RESOURCE_NAME_UPDATE;

    /* The update names the consumer, the session and area, the action and, for unicast over N19mb, the DL F-TEID.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.5.1. */
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "nfcInstanceId", _nmbsmf_mbs_context_nf_instance_id());
    cJSON *session_id = OpenAPI_mbs_session_id_convertToJSON(ctx->mbs_session_id);
    if (session_id) cJSON_AddItemToObject(json, "mbsSessionId", session_id);
    if (ctx->has_area_session_id) cJSON_AddNumberToObject(json, "areaSessionId", ctx->area_session_id);
    cJSON_AddStringToObject(json, "requestedAction",
                            params->action == MBS_CONTEXT_ACTION_START ? "START" : "TERMINATE");
    char *tunnel = __dl_tunnel_info(params->dl_teid, params->dl_ipv4, params->dl_ipv6);
    if (tunnel) {
        cJSON_AddStringToObject(json, "dlTunnelInfo", tunnel);
        ogs_free(tunnel);
    }

    return __build_json_request(&msg, json);
}

ogs_sbi_request_t *_nmbsmf_mbs_context_build_subscribe(void *context, void *data)
{
    _priv_mbs_context_t *ctx = (_priv_mbs_context_t*)context;
    ogs_sbi_message_t msg;

    (void)data;

    __fill_header(&msg, OGS_SBI_HTTP_METHOD_POST);
    msg.h.resource.component[2] = (char*)OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS;

    /* The subscription names the consumer, the session, the events and the notification URI, and may say more.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.9.2. */
    OpenAPI_mbs_session_id_t *session_id = OpenAPI_mbs_session_id_copy(NULL, ctx->mbs_session_id);
    OpenAPI_context_status_subscription_t *subscription = OpenAPI_context_status_subscription_create(
            ogs_strdup(_nmbsmf_mbs_context_nf_instance_id()),
            session_id,
            __make_event_list(ctx->events, ctx->one_time_events, ctx->immediate_report_events),
            ogs_strdup(ctx->notify_uri),
            ctx->correlation_id ? ogs_strdup(ctx->correlation_id) : NULL,
            ctx->expiry_time ? ogs_sbi_gmtime_string(ogs_time_from_sec(ctx->expiry_time)) : NULL);
    OpenAPI_context_status_subscribe_req_data_t *req_data = OpenAPI_context_status_subscribe_req_data_create(subscription);
    cJSON *json = OpenAPI_context_status_subscribe_req_data_convertToJSON(req_data);
    OpenAPI_context_status_subscribe_req_data_free(req_data);

    return __build_json_request(&msg, json);
}

ogs_sbi_request_t *_nmbsmf_mbs_context_build_modify(void *context, void *data)
{
    _priv_mbs_context_t *ctx = (_priv_mbs_context_t*)context;
    const _priv_mbs_context_modify_params_t *params = (const _priv_mbs_context_modify_params_t*)data;
    ogs_sbi_message_t msg;

    __fill_header(&msg, OGS_SBI_HTTP_METHOD_PATCH);
    msg.h.resource.component[2] = (char*)OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS;
    msg.h.resource.component[3] = ctx->subscription_id;
    /* The subscription is addressed with the Binding Indication that its MB-SMF gave for it.
     * Basis: 3GPP TS 29.500 V19.7.1, clause 6.12.2. */
    _binding_indication_set_routing(&msg, ctx->subscription_routing_binding);
    msg.http.content_type = (char*)OGS_SBI_CONTENT_PATCH_TYPE;
    msg.PatchItemList = OpenAPI_list_create();

    /* A subscription is modified in its events, notification URI and expiry time (to extend its life).
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.9.3. */
    if (params->events) {
        OpenAPI_list_t *events = __make_event_list(params->events, params->one_time_events, 0);
        cJSON *array = cJSON_CreateArray();
        OpenAPI_lnode_t *node;
        OpenAPI_list_for_each(events, node) {
            cJSON_AddItemToArray(array, OpenAPI_context_status_event_convertToJSON(node->data));
            OpenAPI_context_status_event_free(node->data);
        }
        OpenAPI_list_free(events);
        _json_patch_t *patch = _json_patch_new(OpenAPI_patch_operation_replace, "/eventList", array);
        OpenAPI_list_add(msg.PatchItemList, patch->item);
        ogs_free(patch);
    }
    if (params->notify_uri) {
        _json_patch_t *patch = _json_patch_new(OpenAPI_patch_operation_replace, "/notifyUri",
                                               cJSON_CreateString(params->notify_uri));
        OpenAPI_list_add(msg.PatchItemList, patch->item);
        ogs_free(patch);
    }
    if (params->expiry_time) {
        char *expiry = ogs_sbi_gmtime_string(ogs_time_from_sec(params->expiry_time));
        _json_patch_t *patch = _json_patch_new(OpenAPI_patch_operation_replace, "/expiryTime", cJSON_CreateString(expiry));
        ogs_free(expiry);
        OpenAPI_list_add(msg.PatchItemList, patch->item);
        ogs_free(patch);
    }

    ogs_sbi_request_t *req = ogs_sbi_build_request(&msg);

    OpenAPI_lnode_t *node;
    OpenAPI_list_for_each(msg.PatchItemList, node) {
        OpenAPI_patch_item_free(node->data);
    }
    OpenAPI_list_free(msg.PatchItemList);

    return req;
}

ogs_sbi_request_t *_nmbsmf_mbs_context_build_unsubscribe(void *context, void *data)
{
    _priv_mbs_context_t *ctx = (_priv_mbs_context_t*)context;
    ogs_sbi_message_t msg;

    (void)data;

    __fill_header(&msg, OGS_SBI_HTTP_METHOD_DELETE);
    msg.h.resource.component[2] = (char*)OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS;
    msg.h.resource.component[3] = ctx->subscription_id;
    /* The subscription is addressed with the Binding Indication that its MB-SMF gave for it.
     * Basis: 3GPP TS 29.500 V19.7.1, clause 6.12.2. */
    _binding_indication_set_routing(&msg, ctx->subscription_routing_binding);

    /* The DELETE targets the subscription resource, named by its subscriptionId.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.10.1. */
    return ogs_sbi_build_request(&msg);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
