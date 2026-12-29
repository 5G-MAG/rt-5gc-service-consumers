/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * Answers of the MB-SMF to the requests of the MBS session contexts, and the ContextStatusNotify requests it sends.
 */
#define _DEFAULT_SOURCE     /* See feature_test_macros(7), for timegm() */
#define _XOPEN_SOURCE       /* See feature_test_macros(7), for strptime() */
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/context_status_notify_req_data.h"
#include "openapi/model/context_status_subscription.h"
#include "openapi/model/problem_details.h"

#include "binding-indication.h"
#include "priv_mbs-context.h"

#include "nmbsmf-mbs-context-handle.h"

#define MBS_CONTEXT_RESOURCE_CONTEXTS "contexts"

static OpenAPI_problem_details_t *__parse_problem(const ogs_sbi_response_t *response)
{
    if (!response || response->status < 400 || !response->http.content) return NULL;
    cJSON *json = cJSON_Parse(response->http.content);
    if (!json) return NULL;
    OpenAPI_problem_details_t *problem = OpenAPI_problem_details_parseFromJSON(json);
    cJSON_Delete(json);
    return problem;
}

static int __result_of(const ogs_sbi_response_t *response)
{
    if (!response) return OGS_ETIMEDOUT;
    return (response->status >= 200 && response->status < 300) ? OGS_DONE : OGS_ERROR;
}

/* The time of a DateTime (UTC, as the MB-SMF writes it), 0 if it cannot be read */
static time_t __time_of(const char *date_time)
{
    struct tm tm = {};
    if (!date_time) return 0;
    char *rest = ogs_strptime(date_time, "%Y-%m-%dT%H:%M:%S", &tm);
    if (!rest) return 0;
    if (rest[0] == '.') {
        rest++;
        while (rest[0] >= '0' && rest[0] <= '9') rest++;
    }
    if (rest[0] != 'Z' || rest[1]) return 0; /* other zone designators are not handled */
    return timegm(&tm);
}

/* The last segment of the Location of the subscription is the subscriptionId */
static char *__subscription_id_of(const ogs_sbi_response_t *response)
{
    const char *location = NULL;
    ogs_hash_index_t *hi;

    if (!response->http.headers) return NULL;
    for (hi = ogs_hash_first(response->http.headers); hi; hi = ogs_hash_next(hi)) {
        if (!ogs_strcasecmp(ogs_hash_this_key(hi), OGS_SBI_LOCATION)) location = ogs_hash_this_val(hi);
    }
    if (!location || !location[0]) return NULL;
    const char *last = strrchr(location, '/');
    const char *id = last ? last + 1 : location;
    if (!id[0]) return NULL;
    return ogs_sbi_url_decode(id);
}

/* The pending request is taken before its callback runs, which can send the next one */
static _priv_mbs_context_pending_t __take(_priv_mbs_context_pending_t *pending)
{
    _priv_mbs_context_pending_t taken = *pending;
    memset(pending, 0, sizeof(*pending));
    return taken;
}

void _nmbsmf_mbs_context_update_response(_priv_mbs_context_t *context, ogs_sbi_response_t *response)
{
    if (!context || !context->update.waiting) return;
    _priv_mbs_context_pending_t pending = __take(&context->update);
    mb_smf_sc_mbs_context_update_cb callback = (mb_smf_sc_mbs_context_update_cb)pending.callback;
    int result = __result_of(response);
    OpenAPI_problem_details_t *problem = (result == OGS_ERROR) ? __parse_problem(response) : NULL;
    mb_smf_sc_mbs_context_update_result_t update_result = {};
    cJSON *json = NULL;
    OpenAPI_ssm_t *ll_ssm = NULL;

    if (response) context->discovered = true;

    /* A 200 OK carries what the SMF needs to start MBS data reception: the Low Layer SSM and the C-TEID of the MB-UPF;
     * a 204 No Content has nothing more.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.5.1. */
    if (result == OGS_DONE && response->status == OGS_SBI_HTTP_STATUS_OK) {
        json = response->http.content ? cJSON_Parse(response->http.content) : NULL;
        if (!json) {
            ogs_error("The 200 OK to a ContextUpdate has no valid ContextUpdateRspData");
            result = OGS_ERROR;
        } else {
            cJSON *item = cJSON_GetObjectItemCaseSensitive(json, "llSsm");
            if (item) {
                ll_ssm = OpenAPI_ssm_parseFromJSON(item);
                update_result.ll_ssm = ll_ssm;
            }
            item = cJSON_GetObjectItemCaseSensitive(json, "cTeid");
            if (item && cJSON_IsNumber(item)) {
                update_result.has_c_teid = true;
                update_result.c_teid = (uint32_t)item->valuedouble;
            }
        }
    }

    if (callback) {
        callback(_priv_mbs_context_to_public(context), result, (result == OGS_DONE) ? &update_result : NULL, problem,
                 pending.callback_data);
    }

    if (ll_ssm) OpenAPI_ssm_free(ll_ssm);
    if (json) cJSON_Delete(json);
    if (problem) OpenAPI_problem_details_free(problem);
}

void _nmbsmf_mbs_context_subscribe_response(_priv_mbs_context_t *context, ogs_sbi_response_t *response)
{
    if (!context || !context->subscribe.waiting) return;
    _priv_mbs_context_pending_t pending = __take(&context->subscribe);
    mb_smf_sc_mbs_context_subscription_cb callback = (mb_smf_sc_mbs_context_subscription_cb)pending.callback;
    int result = __result_of(response);
    OpenAPI_problem_details_t *problem = (result == OGS_ERROR) ? __parse_problem(response) : NULL;
    OpenAPI_context_status_subscribe_rsp_data_t *rsp_data = NULL;

    if (response) context->discovered = true;

    /* The 201 Created has the Location of the subscription and a representation of it, with the reports asked for.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.9.2. */
    if (result == OGS_DONE) {
        cJSON *json = response->http.content ? cJSON_Parse(response->http.content) : NULL;
        char *id = __subscription_id_of(response);
        if (json) {
            rsp_data = OpenAPI_context_status_subscribe_rsp_data_parseFromJSON(json);
            cJSON_Delete(json);
        }
        if (!rsp_data || !rsp_data->subscription || !id) {
            ogs_error("The answer to a ContextStatusSubscribe has no valid subscription and Location");
            result = OGS_ERROR;
            if (id) ogs_free(id);
        } else {
            if (context->subscription_id) ogs_free(context->subscription_id);
            context->subscription_id = id;
            /* The Binding Indication of the response that created the subscription is for the subscription.
             * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1 and 6.12.2. */
            _binding_indication_keep(&context->subscription_routing_binding, NULL, response, true);
            context->expiry_time = __time_of(rsp_data->subscription->expiry_time);
        }
    }

    if (callback) {
        callback(_priv_mbs_context_to_public(context), result, (result == OGS_DONE) ? rsp_data : NULL, problem,
                 pending.callback_data);
    }

    /* The status that an immediate report asked for comes with the response, and is told as the notifications are */
    if (result == OGS_DONE && rsp_data->report_list && context->notify_callback) {
        OpenAPI_lnode_t *node;
        OpenAPI_list_for_each(rsp_data->report_list, node) {
            context->notify_callback(_priv_mbs_context_to_public(context), node->data, context->notify_callback_data);
        }
    }

    if (rsp_data) OpenAPI_context_status_subscribe_rsp_data_free(rsp_data);
    if (problem) OpenAPI_problem_details_free(problem);
}

void _nmbsmf_mbs_context_modify_response(_priv_mbs_context_t *context, ogs_sbi_response_t *response)
{
    if (!context || !context->modify.waiting) return;
    _priv_mbs_context_pending_t pending = __take(&context->modify);
    mb_smf_sc_mbs_context_subscription_cb callback = (mb_smf_sc_mbs_context_subscription_cb)pending.callback;
    int result = __result_of(response);
    OpenAPI_problem_details_t *problem = (result == OGS_ERROR) ? __parse_problem(response) : NULL;

    if (response) context->discovered = true;

    /* The 200 OK has a representation of the subscription as it is now: what it says is what the MB-SMF will do.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.9.3. */
    if (result == OGS_DONE) {
        cJSON *json = response->http.content ? cJSON_Parse(response->http.content) : NULL;
        OpenAPI_context_status_subscription_t *subscription = json ? OpenAPI_context_status_subscription_parseFromJSON(json) : NULL;
        if (json) cJSON_Delete(json);
        if (subscription) {
            context->expiry_time = __time_of(subscription->expiry_time);
            /* A Binding Indication in the response replaces the one held for the subscription; without one it has not changed.
             * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1 and 6.12.2. */
            _binding_indication_keep(&context->subscription_routing_binding, NULL, response, false);
            OpenAPI_context_status_subscription_free(subscription);
        } else if (response->status == OGS_SBI_HTTP_STATUS_OK) {
            ogs_error("The 200 OK to a modification of a subscription has no valid ContextStatusSubscription");
            result = OGS_ERROR;
        }
    }

    if (callback) {
        callback(_priv_mbs_context_to_public(context), result, NULL, problem, pending.callback_data);
    }

    if (problem) OpenAPI_problem_details_free(problem);
}

void _nmbsmf_mbs_context_unsubscribe_response(_priv_mbs_context_t *context, ogs_sbi_response_t *response)
{
    if (!context || !context->unsubscribe.waiting) return;
    _priv_mbs_context_pending_t pending = __take(&context->unsubscribe);
    mb_smf_sc_mbs_context_unsubscribe_cb callback = (mb_smf_sc_mbs_context_unsubscribe_cb)pending.callback;
    int result = __result_of(response);
    OpenAPI_problem_details_t *problem = (result == OGS_ERROR) ? __parse_problem(response) : NULL;

    if (response) context->discovered = true;

    /* "204 No Content" is the answer to the deletion, after which there is no subscription.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.10.1. */
    if (result == OGS_DONE) {
        if (context->subscription_id) ogs_free(context->subscription_id);
        context->subscription_id = NULL;
        if (context->subscription_routing_binding) ogs_free(context->subscription_routing_binding);
        context->subscription_routing_binding = NULL;
        context->expiry_time = 0;
    }

    if (callback) {
        callback(_priv_mbs_context_to_public(context), result, problem, pending.callback_data);
    }

    if (problem) OpenAPI_problem_details_free(problem);
}

_priv_mbs_context_pending_t *_nmbsmf_mbs_context_pending_for_request(_priv_mbs_context_t *context,
                                                                     const ogs_sbi_request_t *request)
{
    if (!context || !request || !request->h.method) return NULL;

    const char *c0 = request->h.resource.component[0];
    const char *c1 = request->h.resource.component[1];
    const char *c2 = request->h.resource.component[2];
    const char *c3 = request->h.resource.component[3];
    if (!c0 || !c1 || strcmp(c0, OGS_SBI_RESOURCE_NAME_MBS_SESSIONS) || strcmp(c1, MBS_CONTEXT_RESOURCE_CONTEXTS)) return NULL;

    if (c2 && !strcmp(c2, OGS_SBI_RESOURCE_NAME_UPDATE) && !c3 && !strcmp(request->h.method, OGS_SBI_HTTP_METHOD_POST)) {
        return &context->update;
    }
    if (c2 && !strcmp(c2, OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS)) {
        if (!c3 && !strcmp(request->h.method, OGS_SBI_HTTP_METHOD_POST)) return &context->subscribe;
        if (c3 && !strcmp(request->h.method, OGS_SBI_HTTP_METHOD_PATCH)) return &context->modify;
        if (c3 && !strcmp(request->h.method, OGS_SBI_HTTP_METHOD_DELETE)) return &context->unsubscribe;
    }
    return NULL;
}

void _nmbsmf_mbs_context_answer(_priv_mbs_context_t *context, const ogs_sbi_request_t *request, ogs_sbi_response_t *response)
{
    _priv_mbs_context_pending_t *pending = _nmbsmf_mbs_context_pending_for_request(context, request);
    if (!pending) return;
    if (pending == &context->update) _nmbsmf_mbs_context_update_response(context, response);
    else if (pending == &context->subscribe) _nmbsmf_mbs_context_subscribe_response(context, response);
    else if (pending == &context->modify) _nmbsmf_mbs_context_modify_response(context, response);
    else _nmbsmf_mbs_context_unsubscribe_response(context, response);
}

void _nmbsmf_mbs_context_request_failed(_priv_mbs_context_t *context, const ogs_sbi_request_t *request)
{
    /* an answer that is no success, with nothing in it */
    ogs_sbi_response_t failure = {};
    failure.status = OGS_SBI_HTTP_STATUS_INTERNAL_SERVER_ERROR;
    _nmbsmf_mbs_context_answer(context, request, &failure);
}

void _nmbsmf_mbs_context_request_timed_out(_priv_mbs_context_t *context, const ogs_sbi_request_t *request)
{
    _nmbsmf_mbs_context_answer(context, request, NULL);
}

static ogs_sbi_response_t *__problem_response(int status, const char *title, const char *detail, const char *cause)
{
    OpenAPI_problem_details_t problem;
    ogs_sbi_message_t message;

    memset(&problem, 0, sizeof(problem));
    problem.is_status = true;
    problem.status = status;
    problem.title = (char*)title;
    problem.detail = (char*)detail;
    problem.cause = (char*)cause;

    memset(&message, 0, sizeof(message));
    message.http.content_type = (char*)"application/problem+json";
    message.ProblemDetails = &problem;

    return ogs_sbi_build_response(&message, status);
}

ogs_sbi_response_t *_nmbsmf_mbs_context_notify(const ogs_sbi_request_t *request)
{
    if (!request || !request->http.content) {
        return __problem_response(OGS_SBI_HTTP_STATUS_BAD_REQUEST, "Bad Request", "No ContextStatusNotifyReqData in the request",
                                  "INVALID_MSG_FORMAT");
    }

    cJSON *json = cJSON_Parse(request->http.content);
    OpenAPI_context_status_notify_req_data_t *notification = json ? OpenAPI_context_status_notify_req_data_parseFromJSON(json) : NULL;
    if (json) cJSON_Delete(json);
    if (!notification) {
        return __problem_response(OGS_SBI_HTTP_STATUS_BAD_REQUEST, "Bad Request", "Not a ContextStatusNotifyReqData",
                                  "INVALID_MSG_FORMAT");
    }

    /* The notification names the subscription by the correlation ID that the subscription gave. */
    _priv_mbs_context_t *context = notification->notify_correlation_id
                                    ? _mbs_context_find_by_correlation_id(notification->notify_correlation_id) : NULL;
    if (!context) {
        OpenAPI_context_status_notify_req_data_free(notification);
        return __problem_response(OGS_SBI_HTTP_STATUS_BAD_REQUEST, "Bad Request",
                                  "No subscription for this notification correlation ID", "RESOURCE_CONTEXT_NOT_FOUND");
    }

    if (notification->report_list && context->notify_callback) {
        OpenAPI_lnode_t *node;
        OpenAPI_list_for_each(notification->report_list, node) {
            context->notify_callback(_priv_mbs_context_to_public(context), node->data, context->notify_callback_data);
        }
    }

    OpenAPI_context_status_notify_req_data_free(notification);

    /* "204 No Content" tells the MB-SMF that the notification has been taken.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.11.1. */
    ogs_sbi_message_t message;
    memset(&message, 0, sizeof(message));
    return ogs_sbi_build_response(&message, OGS_SBI_HTTP_STATUS_NO_CONTENT);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
