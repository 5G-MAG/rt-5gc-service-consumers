/*
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2022 British Broadcasting Corporation
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

#include "pcf-bdt.h"
#include "context.h"
#include "utils.h"

/*
 * Npcf_BDTPolicyControl (TS 29.554 V19.2.1): the bodies are JSON that is read and written here, as the generated models of its data types
 * (BdtPolicyData, TransferPolicy) are those of the Nudr_DataRepository and have other attributes.
 */

/*
 * The features of table 5.8-1 that this consumer supports: BdtNotification_5G (1, the BDT warning notification), PatchCorrection (3, a
 * transfer policy is selected, and the notification enabled or disabled, with a PatchBdtPolicy) and BdtNotifUriPatch (5, which needs 1 and 3).
 */
#define BDT_FEATURE_NOTIFICATION 1
#define BDT_FEATURE_PATCH_CORRECTION 3
#define BDT_FEATURE_NOTIF_URI_PATCH 5
#define BDT_FEATURE(n) ((uint64_t)1 << ((n) - 1))
#define BDT_OFFERED_FEATURES (BDT_FEATURE(BDT_FEATURE_NOTIFICATION) | BDT_FEATURE(BDT_FEATURE_PATCH_CORRECTION) | BDT_FEATURE(BDT_FEATURE_NOTIF_URI_PATCH))
/* what the notification needs on the policy: the feature BdtNotification_5G, and the PatchBdtPolicy that PatchCorrection gives (clause 4.2.3.3) */
#define BDT_WARNING_FEATURES (BDT_FEATURE(BDT_FEATURE_NOTIFICATION) | BDT_FEATURE(BDT_FEATURE_PATCH_CORRECTION))

/* The notification URI is the endpoint of this consumer under this resource; the PCF posts the BDT warning notification to it (clause 5.5.2) */
#define BDT_NOTIFICATION_RESOURCE "bdt-notification"

static char *base_uri(const pcf_session_t *session)
{
    char addr[OGS_ADDRSTRLEN];

    if (!session || !session->pcf_addr)
        return NULL;
    OGS_ADDR(session->pcf_addr, addr);
    return ogs_msprintf(session->pcf_addr->ogs_sa_family == AF_INET6 ?
            "http://[%s]:%d/npcf-bdtpolicycontrol/v1/bdtpolicies" : "http://%s:%d/npcf-bdtpolicycontrol/v1/bdtpolicies",
            addr, OGS_PORT(session->pcf_addr));
}

static OGS_LIST(all_policies);

static void policy_release(pcf_bdt_policy_t *policy)
{
    ogs_assert(policy);
    ogs_list_remove(&all_policies, policy);
    if (policy->xact) ogs_sbi_xact_remove(policy->xact);
    if (policy->uri)
        ogs_free(policy->uri);
    if (policy->bdt_ref_id)
        ogs_free(policy->bdt_ref_id);
    if (policy->transf_policies)
        cJSON_Delete(policy->transf_policies);
    if (policy->candidates)
        cJSON_Delete(policy->candidates);
    if (policy->notif_uri)
        ogs_free(policy->notif_uri);
    if (policy->pending_notif_uri)
        ogs_free(policy->pending_notif_uri);
    if (policy->pending_body)
        cJSON_Delete(policy->pending_body);
    if (policy->pending_method)
        ogs_free(policy->pending_method);
    if (policy->pending_id)
        ogs_free(policy->pending_id);
    if (policy->pending_text)
        ogs_free(policy->pending_text);
    ogs_free(policy);
}

void _pcf_bdt_policies_free_all(void)
{
    pcf_bdt_policy_t *policy = NULL, *next = NULL;

    ogs_list_for_each_safe(&all_policies, next, policy)
        policy_release(policy);
}

void _pcf_bdt_policies_remove_all(pcf_session_t *session)
{
    pcf_bdt_policy_t *policy = NULL, *next = NULL;

    ogs_assert(session);
    ogs_list_for_each_safe(&all_policies, next, policy) {
        if (policy->pcf_session == session)
            policy_release(policy);
    }
}

static bool policy_exists(const pcf_bdt_policy_t *policy)
{
    pcf_bdt_policy_t *p = NULL;

    if (!policy)
        return false;
    ogs_list_for_each(&all_policies, p)
        if (p == policy)
            return true;
    return false;
}

static pcf_bdt_policy_t *policy_new(pcf_session_t *session, pcf_bdt_operation_t operation,
        pcf_bdt_result_callback callback, void *user_data)
{
    pcf_bdt_policy_t *policy = ogs_calloc(1, sizeof(*policy));

    if (!policy)
        return NULL;
    policy->pcf_session = session;
    policy->warn_in_answer = -1;
    policy->operation = operation;
    policy->callback = callback;
    policy->user_data = user_data;
    ogs_list_add(&all_policies, policy);
    return policy;
}

/* The same, for the tests of the library (the answers of a PCF are made up and handed to _pcf_bdt_process_client_event()) */
pcf_bdt_policy_t *_pcf_bdt_policy_new(pcf_session_t *session, pcf_bdt_operation_t operation, pcf_bdt_result_callback callback, void *user_data)
{
    return policy_new(session, operation, callback, user_data);
}

static ogs_sbi_request_t *build_request(const char *method, const char *uri, const char *content)
{
    ogs_sbi_message_t message;
    ogs_sbi_request_t *request = NULL;
    bool patch = !strcmp(method, OGS_SBI_HTTP_METHOD_PATCH);

    memset(&message, 0, sizeof(message));
    message.h.method = (char *)method;
    message.h.uri = (char *)uri;
    request = ogs_sbi_build_request(&message);
    if (request && content) {
        ogs_sbi_header_set(request->http.headers, OGS_SBI_CONTENT_TYPE,
                patch ? OGS_SBI_CONTENT_MERGE_PATCH_TYPE : OGS_SBI_CONTENT_JSON_TYPE);
        request->http.content = ogs_strdup(content);
        request->http.content_length = strlen(content);
    }
    return request;
}

static bool send_discovered(pcf_bdt_policy_t *policy, const char *method, const char *id, cJSON *body);

static bool send_request(pcf_bdt_policy_t *policy, const char *method, const char *uri, cJSON *body)
{
    ogs_sbi_request_t *request = NULL;
    char *text = NULL;
    bool rv;

    /* a policy that was found through the NRF has no session: its requests go the same way, to the resource named by its identifier */
    if (!policy->pcf_session) {
        const char *slash = strrchr(uri, '/');

        return send_discovered(policy, method, (slash && slash[1]) ? slash + 1 : NULL, body);
    }
    text = body ? cJSON_PrintUnformatted(body) : NULL;

    request = build_request(method, uri, text);
    if (text)
        cJSON_free(text);
    if (!request) {
        ogs_error("The request to the BDT policy control service cannot be built");
        return false;
    }
    rv = ogs_sbi_client_send_request(policy->pcf_session->client, client_notify_cb, request, policy);
    if (!rv)
        ogs_error("Error sending request to the BDT policy control service");
    ogs_sbi_request_free(request);
    return rv;
}

/*
 * The URI of the created policy from the Location of the answer. TS 29.501 clause 4.6.1.1.1.2: the Location is an absolute URI or a relative
 * URI reference; the base for a relative one is the target URI of the POST, which is the one of base_uri(). A policy that was found through the NRF
 * has no session: its requests use only the last segment, so the Location is kept as it came.
 */
static char *policy_uri_from_location(const pcf_bdt_policy_t *policy, const char *location)
{
    char *base = NULL, *path = NULL, *result = NULL, *authority_end;

    if (strstr(location, "://") != NULL || !policy->pcf_session)
        return ogs_strdup(location);
    base = base_uri(policy->pcf_session);
    path = _location_path(location, "/npcf-bdtpolicycontrol/v1/bdtpolicies");
    if (base && path && (authority_end = strstr(base, "://")) != NULL && (authority_end = strchr(authority_end + 3, '/')) != NULL)
        result = ogs_msprintf("%.*s%s", (int)(authority_end - base), base, path);
    if (base)
        ogs_free(base);
    if (path)
        ogs_free(path);
    return result ? result : ogs_strdup(location);
}

/* The first request of a policy whose PCF is found through the NRF: built when the NRF has answered and the instance is chosen */
static ogs_sbi_request_t *discovered_request(void *context, void *data)
{
    pcf_bdt_policy_t *policy = context;
    ogs_sbi_message_t message;
    ogs_sbi_request_t *request = NULL;

    if (!policy_exists(policy) || !policy->pending_method)
        return NULL;
    memset(&message, 0, sizeof(message));
    message.h.method = policy->pending_method;
    message.h.service.name = (char *)OpenAPI_service_name_ToString(OpenAPI_service_name_npcf_bdtpolicycontrol);
    message.h.api.version = (char *)OGS_SBI_API_V1;
    message.h.resource.component[0] = (char *)OGS_SBI_RESOURCE_NAME_BDT_POLICIES;
    message.h.resource.component[1] = policy->pending_id;
    request = ogs_sbi_build_request(&message);
    if (request && policy->pending_text) {
        ogs_sbi_header_set(request->http.headers, OGS_SBI_CONTENT_TYPE,
                !strcmp(policy->pending_method, OGS_SBI_HTTP_METHOD_PATCH) ? OGS_SBI_CONTENT_MERGE_PATCH_TYPE : OGS_SBI_CONTENT_JSON_TYPE);
        request->http.content = ogs_strdup(policy->pending_text);
        request->http.content_length = strlen(policy->pending_text);
    }
    return request;
}

static bool send_discovered(pcf_bdt_policy_t *policy, const char *method, const char *id, cJSON *body)
{
    char *text = body ? cJSON_PrintUnformatted(body) : NULL;

    if (policy->pending_method) ogs_free(policy->pending_method);
    if (policy->pending_id) ogs_free(policy->pending_id);
    if (policy->pending_text) ogs_free(policy->pending_text);
    policy->pending_method = ogs_strdup(method);
    policy->pending_id = id ? ogs_strdup(id) : NULL;
    policy->pending_text = text ? ogs_strdup(text) : NULL;
    if (text)
        cJSON_free(text);
    policy->xact = ogs_sbi_xact_add(OGS_INVALID_POOL_ID, &policy->sbi, OpenAPI_service_name_npcf_bdtpolicycontrol, NULL,
            (ogs_sbi_build_f)discovered_request, policy, NULL);
    if (!policy->xact) {
        ogs_error("The transaction to find the PCF cannot be made");
        return false;
    }
    if (ogs_sbi_discover_and_send(policy->xact) != OGS_OK) {
        ogs_error("The PCF cannot be looked up in the NRF");
        ogs_sbi_xact_remove(policy->xact);
        policy->xact = NULL;
        return false;
    }
    return true;
}

/* The notification URI of this consumer, or NULL if the application has no SBI server to receive it (to be released) */
static char *notification_uri(void)
{
    ogs_sbi_server_t *server = ogs_sbi_server_first();
    ogs_sbi_header_t header;

    if (!server || !server->node.addr)
        return NULL;
    memset(&header, 0, sizeof(header));
    header.service.name = (char *)OpenAPI_service_name_ToString(OpenAPI_service_name_npcf_bdtpolicycontrol);
    header.api.version = (char *)OGS_SBI_API_V1;
    header.resource.component[0] = (char *)BDT_NOTIFICATION_RESOURCE;
    return ogs_sbi_server_uri(server, &header);
}

static cJSON *request_json(const pcf_bdt_request_t *r, const char *notif_uri)
{
    cJSON *body = cJSON_CreateObject(), *window = NULL, *volume = NULL, *snssai = NULL;
    char *feat = NULL, sd[8];

    ogs_assert(body);
    cJSON_AddStringToObject(body, "aspId", r->asp_id);
    window = cJSON_AddObjectToObject(body, "desTimeInt");
    ogs_assert(window);
    cJSON_AddStringToObject(window, "startTime", r->start_time);
    cJSON_AddStringToObject(window, "stopTime", r->stop_time);
    cJSON_AddNumberToObject(body, "numOfUes", r->num_of_ues);
    volume = cJSON_AddObjectToObject(body, "volPerUe");
    ogs_assert(volume);
    if (r->total_volume >= 0)
        cJSON_AddNumberToObject(volume, "totalVolume", (double)r->total_volume);
    if (r->downlink_volume >= 0)
        cJSON_AddNumberToObject(volume, "downlinkVolume", (double)r->downlink_volume);
    if (r->uplink_volume >= 0)
        cJSON_AddNumberToObject(volume, "uplinkVolume", (double)r->uplink_volume);
    if (r->duration >= 0)
        cJSON_AddNumberToObject(volume, "duration", (double)r->duration);
    if (r->dnn)
        cJSON_AddStringToObject(body, "dnn", r->dnn);
    if (r->s_nssai) {
        snssai = cJSON_AddObjectToObject(body, "snssai");
        ogs_assert(snssai);
        cJSON_AddNumberToObject(snssai, "sst", r->s_nssai->sst);
        if (r->s_nssai->sd.v != OGS_S_NSSAI_NO_SD_VALUE) {
            snprintf(sd, sizeof(sd), "%06X", (unsigned)r->s_nssai->sd.v);
            cJSON_AddStringToObject(snssai, "sd", sd);
        }
    }
    if (r->inter_group_id)
        cJSON_AddStringToObject(body, "interGroupId", r->inter_group_id);
    if (notif_uri) {
        /* BdtNotification_5G (clause 4.2.2.2): the PCF may re-negotiate the policy, and the notification goes to this URI */
        cJSON_AddTrueToObject(body, "warnNotifReq");
        cJSON_AddStringToObject(body, "notifUri", notif_uri);
    }
    feat = ogs_uint64_to_string(BDT_OFFERED_FEATURES);
    cJSON_AddStringToObject(body, "suppFeat", feat);
    ogs_free(feat);
    return body;
}

static bool request_valid(const pcf_bdt_request_t *r)
{
    return r && r->asp_id && r->start_time && r->stop_time && r->num_of_ues >= 1 &&
        (r->total_volume >= 0 || r->downlink_volume >= 0 || r->uplink_volume >= 0 || r->duration >= 0);
}

/* The body of the Create; when it asks for the BDT warning notification the policy remembers what the PCF is asked for until the PCF accepts it */
static cJSON *create_body(pcf_bdt_policy_t *policy, const pcf_bdt_request_t *request)
{
    char *notif_uri = request->warning_callback ? notification_uri() : NULL;
    cJSON *body = request_json(request, notif_uri);

    if (notif_uri) {
        policy->pending_warning_callback = request->warning_callback;
        policy->pending_warn_enabled = true;
        policy->pending_notif_uri = notif_uri;
    }
    return body;
}

bool pcf_session_create_bdt_policy(pcf_session_t *session, const pcf_bdt_request_t *request,
        pcf_bdt_result_callback callback, void *user_data)
{
    pcf_bdt_policy_t *policy = NULL;
    char *uri = NULL;
    cJSON *body = NULL;
    bool rv;

    if (!session || !callback || !request_valid(request)) {
        ogs_error("The BDT policy request is not complete");
        return false;
    }
    uri = base_uri(session);
    if (!uri)
        return false;
    policy = policy_new(session, PCF_BDT_OP_CREATE, callback, user_data);
    if (!policy) {
        ogs_free(uri);
        return false;
    }
    body = create_body(policy, request);
    rv = send_request(policy, OGS_SBI_HTTP_METHOD_POST, uri, body);
    cJSON_Delete(body);
    ogs_free(uri);
    if (!rv)
        policy_release(policy);
    return rv;
}

bool pcf_session_get_bdt_policy(pcf_session_t *session, const char *bdt_policy_id,
        pcf_bdt_result_callback callback, void *user_data)
{
    pcf_bdt_policy_t *policy = NULL;
    char *base = NULL, *uri = NULL;
    bool rv;

    if (!session || !callback || !bdt_policy_id || !bdt_policy_id[0] || strchr(bdt_policy_id, '/'))
        return false;
    base = base_uri(session);
    if (!base)
        return false;
    uri = ogs_msprintf("%s/%s", base, bdt_policy_id);
    ogs_free(base);
    policy = policy_new(session, PCF_BDT_OP_GET, callback, user_data);
    if (!policy) {
        ogs_free(uri);
        return false;
    }
    policy->uri = ogs_strdup(uri);
    rv = send_request(policy, OGS_SBI_HTTP_METHOD_GET, uri, NULL);
    ogs_free(uri);
    if (!rv)
        policy_release(policy);
    return rv;
}

bool pcf_discover_create_bdt_policy(const pcf_bdt_request_t *request, pcf_bdt_result_callback callback, void *user_data)
{
    pcf_bdt_policy_t *policy = NULL;
    cJSON *body = NULL;
    bool rv;

    if (!callback || !request_valid(request)) {
        ogs_error("The BDT policy request is not complete");
        return false;
    }
    policy = policy_new(NULL, PCF_BDT_OP_CREATE, callback, user_data);
    if (!policy)
        return false;
    body = create_body(policy, request);
    rv = send_discovered(policy, OGS_SBI_HTTP_METHOD_POST, NULL, body);
    cJSON_Delete(body);
    if (!rv)
        policy_release(policy);
    return rv;
}

bool pcf_discover_get_bdt_policy(const char *bdt_policy_id, pcf_bdt_result_callback callback, void *user_data)
{
    pcf_bdt_policy_t *policy = NULL;
    bool rv;

    if (!callback || !bdt_policy_id || !bdt_policy_id[0] || strchr(bdt_policy_id, '/'))
        return false;
    policy = policy_new(NULL, PCF_BDT_OP_GET, callback, user_data);
    if (!policy)
        return false;
    rv = send_discovered(policy, OGS_SBI_HTTP_METHOD_GET, bdt_policy_id, NULL);
    if (!rv)
        policy_release(policy);
    return rv;
}

const char *pcf_bdt_policy_get_ref_id(const pcf_bdt_policy_t *policy)
{
    return policy ? policy->bdt_ref_id : NULL;
}

const char *pcf_bdt_policy_get_uri(const pcf_bdt_policy_t *policy)
{
    return policy ? policy->uri : NULL;
}

int pcf_bdt_policy_get_num_transfer_policies(const pcf_bdt_policy_t *policy)
{
    return (policy && policy->transf_policies) ? cJSON_GetArraySize(policy->transf_policies) : 0;
}

/* A TransferPolicy (table 5.6.2.5-1) of a list of the policy; the strings are the list's */
static bool transfer_policy_read(const cJSON *t, pcf_bdt_transfer_policy_t *out)
{
    cJSON *window = NULL, *item = NULL;

    if (!cJSON_IsObject(t))
        return false;
    memset(out, 0, sizeof(*out));
    item = cJSON_GetObjectItem(t, "transPolicyId");
    out->trans_policy_id = cJSON_IsNumber(item) ? item->valueint : 0;
    item = cJSON_GetObjectItem(t, "ratingGroup");
    out->rating_group = cJSON_IsNumber(item) ? item->valueint : 0;
    window = cJSON_GetObjectItem(t, "recTimeInt");
    item = cJSON_GetObjectItem(window, "startTime");
    out->start_time = cJSON_IsString(item) ? item->valuestring : NULL;
    item = cJSON_GetObjectItem(window, "stopTime");
    out->stop_time = cJSON_IsString(item) ? item->valuestring : NULL;
    item = cJSON_GetObjectItem(t, "maxBitRateDl");
    out->max_bit_rate_dl = cJSON_IsString(item) ? item->valuestring : NULL;
    item = cJSON_GetObjectItem(t, "maxBitRateUl");
    out->max_bit_rate_ul = cJSON_IsString(item) ? item->valuestring : NULL;
    return true;
}

bool pcf_bdt_policy_get_transfer_policy(const pcf_bdt_policy_t *policy, int index, pcf_bdt_transfer_policy_t *out)
{
    if (!policy || !out || index < 0 || !policy->transf_policies)
        return false;
    return transfer_policy_read(cJSON_GetArrayItem(policy->transf_policies, index), out);
}

int pcf_bdt_policy_get_selected_transfer_policy_id(const pcf_bdt_policy_t *policy)
{
    return policy ? policy->selected : 0;
}

/* Is the transfer policy in the list (the transfPolicies of the answer, or the candPolicies of a notification) */
static bool list_has_transfer_policy(const cJSON *list, int trans_policy_id)
{
    const cJSON *t = NULL;
    pcf_bdt_transfer_policy_t policy;

    cJSON_ArrayForEach(t, list) {
        if (transfer_policy_read(t, &policy) && policy.trans_policy_id == trans_policy_id)
            return true;
    }
    return false;
}

bool pcf_bdt_policy_select(pcf_bdt_policy_t *policy, int trans_policy_id)
{
    cJSON *body = NULL, *data = NULL;
    bool candidate = false;

    if (!policy_exists(policy) || !policy->uri || policy->operation != PCF_BDT_OP_NONE)
        return false;
    if (trans_policy_id == 0) {
        /* none is selected: only in the re-negotiation after a BDT warning notification, with the features of the notification (clause 4.2.3.2) */
        if (!policy->renegotiating || (policy->features & BDT_WARNING_FEATURES) != BDT_WARNING_FEATURES) {
            ogs_error("No transfer policy can be selected: the value 0 is for the re-negotiation after a BDT warning notification");
            return false;
        }
    } else if (policy->renegotiating && list_has_transfer_policy(policy->candidates, trans_policy_id)) {
        candidate = true;
    } else if (!list_has_transfer_policy(policy->transf_policies, trans_policy_id)) {
        ogs_error("Transfer policy [%d] was not offered by the PCF", trans_policy_id);
        return false;
    }

    body = cJSON_CreateObject();
    data = cJSON_AddObjectToObject(body, "bdtPolData");
    ogs_assert(body && data);
    cJSON_AddNumberToObject(data, "selTransPolicyId", trans_policy_id);
    policy->operation = PCF_BDT_OP_SELECT;
    policy->pending_selected = trans_policy_id;
    policy->pending_candidate = candidate;
    if (!send_request(policy, OGS_SBI_HTTP_METHOD_PATCH, policy->uri, body)) {
        policy->operation = PCF_BDT_OP_NONE;
        policy->pending_candidate = false;
        cJSON_Delete(body);
        return false;
    }
    cJSON_Delete(body);
    return true;
}

void pcf_bdt_policy_free(pcf_bdt_policy_t *policy)
{
    if (!policy_exists(policy))
        return;
    if (!policy->uri || policy->operation != PCF_BDT_OP_NONE) {
        /* the PCF has not created the policy, or another operation waits for it: there is nothing to delete yet */
        ogs_error("The BDT policy cannot be deleted now");
        return;
    }
    policy->operation = PCF_BDT_OP_DELETE;
    if (!send_request(policy, OGS_SBI_HTTP_METHOD_DELETE, policy->uri, NULL))
        policy_release(policy);
}

int _pcf_bdt_policies_count(void)
{
    pcf_bdt_policy_t *p = NULL;
    int count = 0;

    ogs_list_for_each(&all_policies, p)
        count++;
    return count;
}

void pcf_bdt_policy_release(pcf_bdt_policy_t *policy)
{
    if (!policy_exists(policy))
        return;
    if (policy->operation != PCF_BDT_OP_NONE) {
        /* a request waits for its answer: the object goes with the answer, and nobody is told of it nor of a notification of the PCF */
        policy->released = true;
        policy->callback = NULL;
        policy->warning_callback = NULL;
        return;
    }
    policy_release(policy);
}

/* The BdtPolicy of an answer into the object */
static bool policy_read(pcf_bdt_policy_t *policy, const char *content)
{
    cJSON *doc = content ? cJSON_Parse(content) : NULL, *data = NULL, *item = NULL;

    if (!cJSON_IsObject(doc)) {
        if (doc)
            cJSON_Delete(doc);
        return false;
    }
    data = cJSON_GetObjectItem(doc, "bdtPolData");
    item = cJSON_GetObjectItem(data, "bdtRefId");
    if (!cJSON_IsString(item) || !cJSON_IsArray(cJSON_GetObjectItem(data, "transfPolicies"))) {
        cJSON_Delete(doc);
        return false;
    }
    if (policy->bdt_ref_id)
        ogs_free(policy->bdt_ref_id);
    policy->bdt_ref_id = ogs_strdup(item->valuestring);
    if (policy->transf_policies)
        cJSON_Delete(policy->transf_policies);
    policy->transf_policies = cJSON_DetachItemFromObject(data, "transfPolicies");
    item = cJSON_GetObjectItem(data, "selTransPolicyId");
    policy->selected = cJSON_IsNumber(item) ? item->valueint : 0;
    item = cJSON_GetObjectItem(data, "suppFeat");
    policy->features = cJSON_IsString(item) ? (ogs_uint64_from_string_hexadecimal(item->valuestring) & BDT_OFFERED_FEATURES) : 0;
    /* the request data of the policy (BdtReqData) say whether the PCF sends the BDT warning notification, and where */
    data = cJSON_GetObjectItem(doc, "bdtReqData");
    if (cJSON_IsObject(data)) {
        item = cJSON_GetObjectItem(data, "warnNotifReq");
        if (cJSON_IsBool(item)) {
            policy->warn_in_answer = cJSON_IsTrue(item) ? 1 : 0;
            policy->warn_enabled = cJSON_IsTrue(item) && (policy->features & BDT_FEATURE(BDT_FEATURE_NOTIFICATION));
        }
        item = cJSON_GetObjectItem(data, "notifUri");
        if (cJSON_IsString(item)) {
            if (policy->notif_uri)
                ogs_free(policy->notif_uri);
            policy->notif_uri = ogs_strdup(item->valuestring);
        }
    }
    cJSON_Delete(doc);
    return true;
}

/* The PCF accepted the request that enabled or disabled the BDT warning notification (the Create that asked for it, or the Update) */
static void warning_commit(pcf_bdt_policy_t *policy)
{
    if (!policy->pending_warn_enabled) {
        policy->warn_enabled = false;
        policy->warning_callback = NULL;
    } else if ((policy->features & BDT_FEATURE(BDT_FEATURE_NOTIFICATION)) && policy->warn_in_answer != 0) {
        /* the answer did not say that the notification is not enabled */
        policy->warn_enabled = true;
        policy->warning_callback = policy->pending_warning_callback;
        if (policy->pending_notif_uri) {
            if (policy->notif_uri)
                ogs_free(policy->notif_uri);
            policy->notif_uri = policy->pending_notif_uri;
            policy->pending_notif_uri = NULL;
        }
    }
}

static void warning_clear_pending(pcf_bdt_policy_t *policy)
{
    if (policy->pending_notif_uri)
        ogs_free(policy->pending_notif_uri);
    policy->pending_notif_uri = NULL;
    policy->pending_warning_callback = NULL;
    policy->pending_warn_enabled = false;
}

/* The PCF accepted the selection of a transfer policy, or of none (clause 4.2.3.2): the candidates of the notification are the offered policies if one was selected */
static void selection_accepted(pcf_bdt_policy_t *policy, bool answer_has_policies)
{
    if (policy->pending_candidate && policy->candidates && !answer_has_policies) {
        cJSON_Delete(policy->transf_policies);
        policy->transf_policies = policy->candidates;
        policy->candidates = NULL;
    }
    if (policy->candidates)
        cJSON_Delete(policy->candidates);
    policy->candidates = NULL;
    policy->renegotiating = false;
}

static const char *last_segment(const char *uri)
{
    const char *p = uri ? strrchr(uri, '/') : NULL;

    return (p && p[1]) ? p + 1 : NULL;
}

/* The NRF has answered the discovery of the PCF: the first request goes to the instance that it named */
static void discovered_nf_instance(pcf_bdt_policy_t *policy, ogs_sbi_xact_t *xact, ogs_sbi_response_t *response)
{
    ogs_sbi_message_t message;
    ogs_sbi_nf_instance_t *nf_instance = NULL;
    char *method;
    pcf_bdt_result_t result;
    pcf_bdt_result_callback callback = policy->callback;
    void *user_data = policy->user_data;

    method = response->h.method;
    response->h.method = NULL;
    ogs_sbi_header_free(&response->h);
    response->h.method = method;
    /* the discovery of the NRF answers with a SearchResult: without one no PCF can be taken from the answer */
    if (ogs_sbi_parse_response(&message, response) == OGS_OK && message.SearchResult) {
        /* a result that cannot be cached (validityPeriod 0, TS 29.510 table 6.2.6.2.2-1) still names the PCFs; the handler of Open5GS asserts on 0 */
        if (message.SearchResult->validity_period == 0)
            message.SearchResult->validity_period = 1;
        ogs_nnrf_disc_handle_nf_discover_search_result(message.SearchResult);
        nf_instance = ogs_sbi_nf_instance_find_by_service(xact->service_name, xact->requester_nf_type);
    }
    ogs_sbi_message_free(&message);
    if (nf_instance) {
        if (ogs_sbi_send_request_to_nf_instance(nf_instance, xact))
            return;
        /* the transaction is gone with the failure: the requester is told, as when the NRF knows no PCF */
        ogs_error("The request cannot be sent to the PCF that the NRF found");
        policy->xact = NULL;
    } else {
        /* the NRF knows no PCF with the service: the requester is told */
        ogs_error("The NRF found no PCF with the BDT policy control service");
    }
    memset(&result, 0, sizeof(result));
    result.operation = policy->operation;
    policy->operation = PCF_BDT_OP_NONE;
    policy_release(policy);
    if (callback)
        callback(NULL, &result, user_data);
}

bool _pcf_bdt_process_timer_event(ogs_event_t *e)
{
    ogs_sbi_xact_t *xact = NULL;
    pcf_bdt_policy_t *policy = NULL;
    pcf_bdt_result_t result;
    pcf_bdt_result_callback callback;
    void *user_data;

    if (e->timer_id != OGS_TIMER_SBI_CLIENT_WAIT)
        return false;
    xact = ogs_sbi_xact_find_by_id(OGS_POINTER_TO_UINT(e->sbi.data));
    if (!xact || !xact->sbi_object)
        return false;
    policy = ogs_container_of(xact->sbi_object, pcf_bdt_policy_t, sbi);
    if (!policy_exists(policy) || policy->xact != xact)
        return false;

    ogs_error("Timed out trying to reach a PCF with the BDT policy control service");
    memset(&result, 0, sizeof(result));
    result.operation = policy->operation;
    callback = policy->callback;
    user_data = policy->user_data;
    policy->operation = PCF_BDT_OP_NONE;
    policy_release(policy);
    if (callback)
        callback(NULL, &result, user_data);
    return true;
}

bool _pcf_bdt_process_client_event(ogs_event_t *e)
{
    pcf_bdt_policy_t *policy = e->sbi.data;
    ogs_sbi_response_t *response = e->sbi.response;
    ogs_sbi_xact_t *xact = NULL;
    pcf_bdt_result_t result;
    cJSON *problem = NULL, *item = NULL;
    const char *content = NULL, *location = NULL;
    bool release = false, done = false;

    if (!policy_exists(policy)) {
        /* the answer to a request that went through the NRF carries the id of its transaction */
        xact = ogs_sbi_xact_find_by_id(OGS_POINTER_TO_UINT(e->sbi.data));
        if (!xact || !xact->sbi_object)
            return false;
        policy = ogs_container_of(xact->sbi_object, pcf_bdt_policy_t, sbi);
        if (!policy_exists(policy) || policy->xact != xact)
            return false;
        if (e->sbi.state == OGS_OK && response && response->status == OGS_SBI_HTTP_STATUS_OK && response->h.uri &&
                strstr(response->h.uri, "nf-instances")) {
            /* the NRF's answer to the discovery */
            discovered_nf_instance(policy, xact, response);
            ogs_sbi_response_free(response);
            return true;
        }
        /* the answer of the PCF: the transaction is over */
        ogs_sbi_xact_remove(xact);
        policy->xact = NULL;
    }

    memset(&result, 0, sizeof(result));
    result.operation = policy->operation;
    policy->warn_in_answer = -1;
    if (policy->released) {
        /* the object was released while the request waited: whatever the answer is, it ends here */
        policy_release(policy);
        if (response)
            ogs_sbi_response_free(response);
        return true;
    }
    if (e->sbi.state == OGS_DONE) {
        /* the application shuts down: the request was cut off, nobody is told */
        policy_release(policy);
        if (response)
            ogs_sbi_response_free(response);
        return true;
    }

    if (e->sbi.state == OGS_OK && response) {
        result.http_status = response->status;
        content = response->http.content;
        location = ogs_sbi_header_get(response->http.headers, OGS_SBI_LOCATION);
        if (response->status >= 400 && content) {
            problem = cJSON_Parse(content);
            if (cJSON_IsObject(problem)) {
                item = cJSON_GetObjectItem(problem, "title");
                result.problem_title = cJSON_IsString(item) ? item->valuestring : NULL;
                item = cJSON_GetObjectItem(problem, "detail");
                result.problem_detail = cJSON_IsString(item) ? item->valuestring : NULL;
                item = cJSON_GetObjectItem(problem, "cause");
                result.problem_cause = cJSON_IsString(item) ? item->valuestring : NULL;
            }
        }
    }

    switch (policy->operation) {
    case PCF_BDT_OP_CREATE:
        if (result.http_status == OGS_SBI_HTTP_STATUS_CREATED && location && policy_read(policy, content)) {
            policy->uri = policy_uri_from_location(policy, location);
            if (policy->pending_warning_callback)
                warning_commit(policy);
            result.success = true;
        } else {
            if (result.http_status == OGS_SBI_HTTP_STATUS_SEE_OTHER)
                result.existing_policy_id = last_segment(location);
            release = true;
        }
        break;
    case PCF_BDT_OP_GET:
        if (result.http_status == OGS_SBI_HTTP_STATUS_OK && policy_read(policy, content)) {
            result.success = true;
            /* a policy that was asked for through the NRF knows its resource from the request that was sent */
            if (!policy->uri && response->h.uri)
                policy->uri = ogs_strdup(response->h.uri);
        } else {
            release = true;
        }
        break;
    case PCF_BDT_OP_SELECT:
        if (result.http_status == OGS_SBI_HTTP_STATUS_OK && policy_read(policy, content)) {
            selection_accepted(policy, true);
            result.success = true;
        } else if (result.http_status == OGS_SBI_HTTP_STATUS_NO_CONTENT) {
            policy->selected = policy->pending_selected;
            selection_accepted(policy, false);
            result.success = true;
        }
        policy->pending_candidate = false;
        break;
    case PCF_BDT_OP_WARNING:
        /* clause 4.2.3.3: the PCF acknowledges as described in clause 4.2.3.2, with 204 No Content or 200 OK with the BdtPolicy */
        if ((result.http_status == OGS_SBI_HTTP_STATUS_OK && policy_read(policy, content)) ||
                result.http_status == OGS_SBI_HTTP_STATUS_NO_CONTENT) {
            warning_commit(policy);
            result.success = true;
        }
        break;
    case PCF_BDT_OP_DELETE:
        result.success = result.http_status == OGS_SBI_HTTP_STATUS_NO_CONTENT;
        release = true;
        break;
    default:
        done = true;
        break;
    }

    if (!done) {
        pcf_bdt_result_callback callback = policy->callback;
        void *user_data = policy->user_data;

        warning_clear_pending(policy);
        policy->operation = PCF_BDT_OP_NONE;
        if (callback)
            callback(policy, &result, user_data);
        if (release && policy_exists(policy))
            policy_release(policy);
    }
    if (problem)
        cJSON_Delete(problem);
    if (response)
        ogs_sbi_response_free(response);
    return true;
}

/*
 * The BDT warning notification (clause 4.2.4.2): the PCF posts the Notification to the notification URI that this consumer gave
 */
static pcf_bdt_policy_t *policy_find_by_ref_id(const char *bdt_ref_id)
{
    pcf_bdt_policy_t *p = NULL;

    ogs_list_for_each(&all_policies, p)
        if (p->bdt_ref_id && !strcmp(p->bdt_ref_id, bdt_ref_id))
            return p;
    return NULL;
}

/* A TimeWindow (startTime and stopTime are mandatory) */
static bool time_window_valid(const cJSON *window)
{
    return cJSON_IsObject(window) && cJSON_IsString(cJSON_GetObjectItem(window, "startTime")) &&
        cJSON_IsString(cJSON_GetObjectItem(window, "stopTime"));
}

/* The candPolicies of a Notification: one or more TransferPolicy, each with the mandatory transPolicyId, ratingGroup and recTimeInt */
static bool candidates_valid(const cJSON *list)
{
    const cJSON *t = NULL;

    if (!cJSON_IsArray(list) || cJSON_GetArraySize(list) < 1)
        return false;
    cJSON_ArrayForEach(t, list) {
        if (!cJSON_IsObject(t) || !cJSON_IsNumber(cJSON_GetObjectItem(t, "transPolicyId")) ||
                !cJSON_IsNumber(cJSON_GetObjectItem(t, "ratingGroup")) || !time_window_valid(cJSON_GetObjectItem(t, "recTimeInt")))
            return false;
    }
    return true;
}

static void send_notification_error(ogs_sbi_stream_t *stream, int status, ogs_sbi_message_t *message, const char *title, const char *detail)
{
    ogs_error("BDT warning notification: %s", detail);
    ogs_assert(true == ogs_sbi_server_send_error(stream, status, message, title, detail, NULL));
}

bool _pcf_bdt_process_server_event(ogs_event_t *e, ogs_sbi_stream_t *stream)
{
    ogs_sbi_request_t *request = e->sbi.request;
    ogs_sbi_header_t header;
    ogs_sbi_message_t message;
    ogs_sbi_response_t *response = NULL;
    pcf_bdt_policy_t *policy = NULL;
    cJSON *doc = NULL, *item = NULL, *window = NULL;
    pcf_bdt_notification_t notification;
    pcf_bdt_transfer_policy_t *candidates = NULL;
    bool ours = false;
    int i;

    if (!request || !request->h.uri || !strstr(request->h.uri, OpenAPI_service_name_ToString(OpenAPI_service_name_npcf_bdtpolicycontrol)))
        return false;

    /* the header is read from a copy: the request goes on to the handlers of the application if it is not for this consumer */
    memset(&header, 0, sizeof(header));
    header.uri = request->h.uri;
    if (ogs_sbi_parse_header(&message, &header) != OGS_OK) {
        ogs_sbi_header_free(&header);
        return false;
    }
    ours = message.h.service.name && message.h.resource.component[0] &&
        !strcmp(message.h.service.name, OpenAPI_service_name_ToString(OpenAPI_service_name_npcf_bdtpolicycontrol)) &&
        !strcmp(message.h.resource.component[0], BDT_NOTIFICATION_RESOURCE);
    if (!ours) {
        ogs_sbi_header_free(&header);
        return false;
    }

    if (!request->h.method || strcmp(request->h.method, OGS_SBI_HTTP_METHOD_POST)) {
        send_notification_error(stream, OGS_SBI_HTTP_STATUS_METHOD_NOT_ALLOWED, &message, "Method not allowed",
                "The BDT notification is received with the POST method");
        goto done;
    }
    doc = request->http.content ? cJSON_Parse(request->http.content) : NULL;
    item = cJSON_GetObjectItem(doc, "bdtRefId");
    if (!cJSON_IsObject(doc) || !cJSON_IsString(item)) {
        send_notification_error(stream, OGS_SBI_HTTP_STATUS_BAD_REQUEST, &message, "Bad content",
                "The Notification has no bdtRefId, or is not a JSON object");
        goto done;
    }
    window = cJSON_GetObjectItem(doc, "timeWindow");
    if ((window && !time_window_valid(window)) ||
            (cJSON_GetObjectItem(doc, "candPolicies") && !candidates_valid(cJSON_GetObjectItem(doc, "candPolicies")))) {
        send_notification_error(stream, OGS_SBI_HTTP_STATUS_BAD_REQUEST, &message, "Bad content",
                "The timeWindow or a candidate transfer policy of the Notification is not valid");
        goto done;
    }
    policy = policy_find_by_ref_id(item->valuestring);
    if (!policy || !policy->warn_enabled || !policy->warning_callback) {
        /* the specification is silent on this error: the BDT policy is not one that this consumer has the notification enabled for */
        send_notification_error(stream, OGS_SBI_HTTP_STATUS_NOT_FOUND, &message, "Not found",
                "No BDT policy of this consumer has the BDT warning notification enabled for the BDT reference ID");
        goto done;
    }

    /* the candidates stay selectable (pcf_bdt_policy_select()) until a selection is accepted */
    if (policy->candidates)
        cJSON_Delete(policy->candidates);
    policy->candidates = cJSON_DetachItemFromObject(doc, "candPolicies");
    policy->renegotiating = true;
    memset(&notification, 0, sizeof(notification));
    notification.bdt_ref_id = item->valuestring;
    if (window) {
        notification.window_start = cJSON_GetObjectItem(window, "startTime")->valuestring;
        notification.window_stop = cJSON_GetObjectItem(window, "stopTime")->valuestring;
    }
    notification.num_candidates = policy->candidates ? cJSON_GetArraySize(policy->candidates) : 0;
    if (notification.num_candidates > 0) {
        candidates = ogs_calloc(notification.num_candidates, sizeof(*candidates));
        ogs_assert(candidates);
        for (i = 0; i < notification.num_candidates; i++)
            transfer_policy_read(cJSON_GetArrayItem(policy->candidates, i), &candidates[i]);
        notification.candidates = candidates;
    }
    /* the AF is told, and the receipt is acknowledged (clause 4.2.4.2, step 2) */
    policy->warning_callback(policy, &notification, policy->user_data);
    if (candidates)
        ogs_free(candidates);
    response = ogs_sbi_build_response(&message, OGS_SBI_HTTP_STATUS_NO_CONTENT);
    ogs_assert(response);
    ogs_assert(true == ogs_sbi_server_send_response(stream, response));

done:
    if (doc)
        cJSON_Delete(doc);
    ogs_sbi_header_free(&header);
    return true;
}

int pcf_bdt_policy_warning_notifications(pcf_bdt_policy_t *policy, bool enabled, pcf_bdt_notification_callback callback)
{
    cJSON *body = NULL, *data = NULL;
    char *uri = NULL;
    bool same_uri = false;

    if (!policy_exists(policy) || !policy->uri || policy->operation != PCF_BDT_OP_NONE)
        return -1;
    if (!enabled) {
        if (!policy->warn_enabled)
            return 0;
        /* the notification of another consumer is not stopped here */
        if (!policy->warning_callback || (policy->features & BDT_WARNING_FEATURES) != BDT_WARNING_FEATURES)
            return -1;
    } else {
        if (!callback)
            return -1;
        uri = notification_uri();
        if (!uri)
            return -1;
        same_uri = policy->notif_uri && !strcmp(policy->notif_uri, uri);
        if (policy->warn_enabled && same_uri) {
            /* the PCF sends it to this consumer already */
            policy->warning_callback = callback;
            ogs_free(uri);
            return 0;
        }
        /* the PCF sends it to another consumer: its notification URI is not taken over */
        if (policy->warn_enabled && policy->notif_uri && !policy->warning_callback) {
            ogs_free(uri);
            return -1;
        }
        /* the notification URI is set with BdtNotifUriPatch; without it the PCF has to have the one of this consumer already */
        if ((policy->features & BDT_WARNING_FEATURES) != BDT_WARNING_FEATURES ||
                (!same_uri && !(policy->features & BDT_FEATURE(BDT_FEATURE_NOTIF_URI_PATCH)))) {
            ogs_free(uri);
            return -1;
        }
    }

    /* clause 4.2.3.3: a PatchBdtPolicy with warnNotifReq in its bdtReqData */
    body = cJSON_CreateObject();
    data = cJSON_AddObjectToObject(body, "bdtReqData");
    ogs_assert(body && data);
    cJSON_AddBoolToObject(data, "warnNotifReq", enabled);
    if (enabled && (policy->features & BDT_FEATURE(BDT_FEATURE_NOTIF_URI_PATCH)))
        cJSON_AddStringToObject(data, "notifUri", uri);
    policy->operation = PCF_BDT_OP_WARNING;
    warning_clear_pending(policy);
    policy->pending_warn_enabled = enabled;
    policy->pending_warning_callback = enabled ? callback : NULL;
    policy->pending_notif_uri = enabled ? uri : NULL;
    uri = NULL;
    if (!send_request(policy, OGS_SBI_HTTP_METHOD_PATCH, policy->uri, body)) {
        policy->operation = PCF_BDT_OP_NONE;
        warning_clear_pending(policy);
        cJSON_Delete(body);
        return -1;
    }
    cJSON_Delete(body);
    return 1;
}

bool pcf_bdt_policy_warnings_enabled(const pcf_bdt_policy_t *policy)
{
    return policy_exists(policy) && policy->warn_enabled && policy->warning_callback;
}

void pcf_bdt_policy_set_user_data(pcf_bdt_policy_t *policy, void *user_data)
{
    if (policy_exists(policy))
        policy->user_data = user_data;
}
