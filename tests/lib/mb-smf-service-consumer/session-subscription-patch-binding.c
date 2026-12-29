/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The answer of the MB-SMF to the update of a status subscription (the PATCH on the individual subscription resource), on the library sources as
 * they are: the Binding Indication it may give is for the subscription, and replaces the one the consumer holds for it.
 * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1 and 6.12.2.
 * Baseline: TS 29.500 V19.7.1, TS 29.532 V19.3.0
 */
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/create_rsp_data.h"

#include "context.h"
#include "nmbsmf-mbs-session-build.h"
#include "nmbsmf-mbs-session-handle.h"
#include "priv_mbs-session.h"
#include "priv_mbs-status-subscription.h"

#include "real-session-seams.h"
#include "unit-test.h"

#define UT_LOCATION "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/3f1c"
#define UT_SUBSCRIPTION_LOCATION "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/subscriptions/sub-4"
#define UT_BINDING_A "bl=nf-set; nfset=set1.smfset.5gc.mnc012.mcc345"
#define UT_BINDING_B "bl=nf-instance; nfinst=54804518-4191-46b3-955c-ac631f953ed8; nfset=set1.smfset.5gc.mnc012.mcc345"

static const char *__routing_binding_of_update(_priv_mbs_session_t *session, _priv_mbs_status_subscription_t *subsc)
{
    static char value[256];
    ogs_sbi_request_t *request = _nmbsmf_mbs_session_build_status_subscription_update((void*)session, (void*)subsc);
    ogs_hash_index_t *hi;
    bool found = false;

    value[0] = '\0';
    for (hi = request ? ogs_hash_first(request->http.headers) : NULL; hi; hi = ogs_hash_next(hi)) {
        if (!ogs_strcasecmp(ogs_hash_this_key(hi), OGS_SBI_CUSTOM_ROUTING_BINDING)) {
            snprintf(value, sizeof(value), "%s", (const char *)ogs_hash_this_val(hi));
            found = true;
        }
    }
    if (request) ogs_sbi_request_free(request);
    return found ? value : NULL;
}

/* The status subscription of a session, made by the 201 of the MB-SMF that has no binding */
static _priv_mbs_status_subscription_t *__subscription_of(_priv_mbs_session_t *session)
{
    _priv_mbs_status_subscription_t *subsc = ogs_calloc(1, sizeof(*subsc));
    ogs_sbi_message_t message;
    ogs_sbi_response_t *response = ogs_sbi_response_new();
    const char *body = "{\"subscription\":{\"mbsSessionId\":{\"tmgi\":{\"mbsServiceId\":\"000042\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}},"
                       "\"eventList\":[{\"eventType\":\"BROADCAST_DELIVERY_STATUS\"}],\"notifyUri\":\"http://127.0.0.1:7777/n/1\",\"notifyCorrelationId\":\"corr-1\"},"
                       "\"eventList\":{\"eventReportList\":[{\"eventType\":\"BROADCAST_DELIVERY_STATUS\",\"timeStamp\":\"2026-12-29T10:00:00Z\"}]}}";

    subsc->flags = MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS;
    subsc->correlation_id = ogs_strdup("corr-1");
    subsc->session = session;
    subsc->cache = ogs_calloc(1, sizeof(*subsc->cache));
    subsc->cache->notif_url = ogs_strdup("http://127.0.0.1:7777/n/1");
    subsc->cache->notif_server = (ogs_sbi_server_t*)subsc;
    ogs_list_add(&session->new_subscriptions, subsc);

    memset(&message, 0, sizeof(message));
    response->status = OGS_SBI_HTTP_STATUS_CREATED;
    response->http.content = ogs_strdup(body);
    response->http.content_length = strlen(body);
    message.res_status = OGS_SBI_HTTP_STATUS_CREATED;
    message.http.location = ogs_strdup(UT_SUBSCRIPTION_LOCATION);
    _nmbsmf_mbs_session_subscription_response(session, &message, response);
    ogs_free(message.http.location);
    ogs_sbi_response_free(response);
    return subsc;
}

static void __subscription_updated(_priv_mbs_session_t *session, const char *subscription_id, int status, const char *binding)
{
    ogs_sbi_response_t *response = ogs_sbi_response_new();

    response->status = status;
    if (binding) ogs_sbi_header_set(response->http.headers, OGS_SBI_CUSTOM_BINDING, binding);
    _nmbsmf_mbs_session_subscription_patch_response(session, subscription_id, response);
    ogs_sbi_response_free(response);
}

/*
 * Case dd7eba51b822: the Binding Indication in the response that updates a subscription replaces the one held for the subscription, a response without
 * one leaves it, and a refusal is no answer about the binding.
 * Basis: TS 29.500 V19.7.1 clause 6.12.1: “service response creating an implicit or explicit subscription or updating a subscription, or as part of a notification request, to be used for subsequent operations on the subscription (see clause 4.17.12.4 of TS 23.502 [4]);”
 */
static bool test_dd7eba51b822_subscription_binding_is_replaced_by_the_answer_to_its_update(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    _priv_mbs_status_subscription_t *subsc;
    const char *routing;

    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = false;
    subsc = __subscription_of(session);
    UT_STR_EQUAL(subsc->id, "sub-4");

    routing = __routing_binding_of_update(session, subsc);
    UT_STR_NULL(routing);

    __subscription_updated(session, "sub-4", 200, UT_BINDING_A);
    routing = __routing_binding_of_update(session, subsc);
    UT_STR_EQUAL(routing, UT_BINDING_A);

    /* no Binding Indication: it has not changed */
    __subscription_updated(session, "sub-4", 204, NULL);
    routing = __routing_binding_of_update(session, subsc);
    UT_STR_EQUAL(routing, UT_BINDING_A);

    /* a refusal says nothing about the binding, and neither does an answer about a subscription that the session has not */
    __subscription_updated(session, "sub-4", 404, UT_BINDING_B);
    __subscription_updated(session, "sub-9", 200, UT_BINDING_B);
    routing = __routing_binding_of_update(session, subsc);
    UT_STR_EQUAL(routing, UT_BINDING_A);

    __subscription_updated(session, "sub-4", 200, UT_BINDING_B);
    routing = __routing_binding_of_update(session, subsc);
    UT_STR_EQUAL(routing, UT_BINDING_B);

    ogs_hash_set(session->active_subscriptions, subsc->id, OGS_HASH_KEY_STRING, NULL);
    ogs_free(subsc->routing_binding);
    ogs_free(subsc->id);
    ogs_free(subsc->correlation_id);
    ogs_free(subsc->cache->notif_url);
    ogs_free(subsc->cache);
    ogs_free(subsc);
    _mbs_session_delete(session);
    return true;
}

static const unit_test_t test_dd7eba51b822_subscription_binding_is_replaced_by_the_answer_to_its_update_desc = {
    .name = "nmbsmf-mbs-session: case dd7eba51b822 the answer to the update of a status subscription replaces its Binding Indication",
    .fn = test_dd7eba51b822_subscription_binding_is_replaced_by_the_answer_to_its_update
};

__attribute__ ((constructor))
static void _init_session_subscription_patch_binding_fn()
{
    register_unit_test(&test_dd7eba51b822_subscription_binding_is_replaced_by_the_answer_to_its_update_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
