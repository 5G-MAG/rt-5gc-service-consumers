/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The Binding Indication that the MB-SMF gives in a response for a resource it owns, on the library sources as they are: the consumer keeps it
 * with the resource (the MBS Session, its status subscription, an allocated TMGI, the subscription of an MBS session context) and sends it back
 * as the 3gpp-Sbi-Routing-Binding header of the later requests that target that resource.
 * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1, 6.12.2, 5.2.3.2.5 and 5.2.3.2.6.
 * Baseline: TS 29.500 V19.7.1, TS 29.532 V19.3.0
 */
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/create_rsp_data.h"
#include "openapi/model/plmn_id.h"
#include "openapi/model/tmgi.h"
#include "openapi/model/tmgi_allocated.h"

#include "context.h"
#include "nmbsmf-mbs-context-handle.h"
#include "nmbsmf-mbs-session-build.h"
#include "nmbsmf-mbs-session-handle.h"
#include "nmbsmf-tmgi-build.h"
#include "nmbsmf-tmgi-handle.h"
#include "priv_mbs-context.h"
#include "priv_mbs-session.h"
#include "priv_mbs-status-subscription.h"
#include "priv_tmgi.h"

#include "real-session-seams.h"
#include "unit-test.h"

#define UT_LOCATION "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/3f1c"
#define UT_SUBSCRIPTION_LOCATION "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/subscriptions/sub-4"
#define UT_CONTEXT_SUBSCRIPTION_LOCATION "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/contexts/subscriptions/sub-77"
#define UT_TMGI_SESSION_ID "{\"tmgi\":{\"mbsServiceId\":\"000042\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}}"
#define UT_RSP_SSM \
    "\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}}"

/* The binding indications of the answers of these tests, and what the routing binding of each is (TS 29.500 V19.7.1 clause 5.2.3.2.5, EXAMPLES 2 and 3) */
#define UT_BINDING_A "bl=nf-set; nfset=set1.smfset.5gc.mnc012.mcc345"
#define UT_BINDING_B "bl=nf-instance; nfinst=54804518-4191-46b3-955c-ac631f953ed8; nfset=set1.smfset.5gc.mnc012.mcc345"
#define UT_BINDING_NO_REDUNDANCY \
    "bl=nfservice-instance; nfservinst=xyz; nfinst=54804518-4191-46b3-955c-ac631f953ed8; no-redundancy=true"

/* The call is made once: the helpers build a request each time */
#define ROUTING_IS(CALL, WANT) do { const char *routing_ = (CALL); UT_STR_EQUAL(routing_, WANT); } while (0)
#define ROUTING_NONE(CALL) do { const char *routing_ = (CALL); UT_STR_NULL(routing_); } while (0)

/* The value of the 3gpp-Sbi-Routing-Binding header of a request, NULL when it has none */
static const char *__routing_binding(const ogs_sbi_request_t *request)
{
    ogs_hash_index_t *hi;

    if (!request || !request->http.headers) return NULL;
    for (hi = ogs_hash_first(request->http.headers); hi; hi = ogs_hash_next(hi)) {
        if (!ogs_strcasecmp(ogs_hash_this_key(hi), OGS_SBI_CUSTOM_ROUTING_BINDING)) return ogs_hash_this_val(hi);
    }
    return NULL;
}

/* The update, and the release, of a session that the library builds now */
static const char *__update_routing_binding(_priv_mbs_session_t *session)
{
    static char value[256];
    ogs_sbi_request_t *request = _nmbsmf_mbs_session_build_update((void*)session, NULL);
    const char *header = __routing_binding(request);

    value[0] = '\0';
    if (header) snprintf(value, sizeof(value), "%s", header);
    if (request) ogs_sbi_request_free(request);
    return header ? value : NULL;
}

static const char *__remove_routing_binding(_priv_mbs_session_t *session)
{
    static char value[256];
    ogs_sbi_request_t *request = _nmbsmf_mbs_session_build_remove((void*)session, NULL);
    const char *header = __routing_binding(request);

    value[0] = '\0';
    if (header) snprintf(value, sizeof(value), "%s", header);
    if (request) ogs_sbi_request_free(request);
    return header ? value : NULL;
}

/* The Create response of the MB-SMF for a multicast MBS session that the consumer identified by an SSM, with the 3gpp-Sbi-Binding header given (NULL for none) */
static ogs_sbi_message_t *__create_response(const char *binding)
{
    ogs_sbi_message_t *message = ogs_calloc(1, sizeof(*message));
    cJSON *json = cJSON_Parse("{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"MULTICAST\"}}");

    message->res_status = OGS_SBI_HTTP_STATUS_CREATED;
    message->http.location = ogs_strdup(UT_LOCATION);
    message->http.custom.binding = binding ? ogs_strdup(binding) : NULL;
    message->CreateRspData = OpenAPI_create_rsp_data_parseFromJSON(json);
    cJSON_Delete(json);
    return message;
}

static void __free_response(ogs_sbi_message_t *message)
{
    if (!message) return;
    if (message->CreateRspData) OpenAPI_create_rsp_data_free(message->CreateRspData);
    if (message->http.location) ogs_free(message->http.location);
    if (message->http.custom.binding) ogs_free(message->http.custom.binding);
    ogs_free(message);
}

static _priv_mbs_session_t *__new_session(void)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = false;
    return session;
}

/* The answer of the MB-SMF to the PATCH of the session: 204 No Content with the binding given (NULL for none) */
static void __session_patched(_priv_mbs_session_t *session, const char *binding)
{
    ogs_sbi_message_t message;
    ogs_sbi_response_t response;

    memset(&message, 0, sizeof(message));
    memset(&response, 0, sizeof(response));
    message.res_status = OGS_SBI_HTTP_STATUS_NO_CONTENT;
    response.status = OGS_SBI_HTTP_STATUS_NO_CONTENT;
    message.http.custom.binding = (char *)binding;
    _nmbsmf_mbs_session_patch_response(session, &message, &response);
}

/*
 * Case dd7eba51b822: the MB-SMF gives a Binding Indication in the response that creates an MBS Session, and the consumer sends it back, as
 * the Routing Binding Indication, in the requests that target the session later: the Update and the Release. Before the response there is none.
 * Basis: TS 29.500 V19.7.1 clause 6.12.2: “The NF Service Consumer shall store the Binding Indication received from the NF Service Producer and include it in a 3gpp-Sbi-Routing-Binding header in subsequent related service requests targeting the NF Service Resource.”
 */
static bool test_dd7eba51b822_session_requests_carry_the_binding_of_the_mb_smf(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    ogs_sbi_message_t *message = __create_response(UT_BINDING_B "; recoverytime= \"Tue, 04 Feb 2020 08:49:37 GMT\"");

    UT_PTR_NOT_NULL(message->CreateRspData);
    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);

    /* the routing binding has the binding level and the entity IDs, and not the recovery time that only the Binding Indication has */
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_B);
    ROUTING_IS(__remove_routing_binding(session), UT_BINDING_B);

    __free_response(message);
    _mbs_session_delete(session);
    return true;
}

/* An MBS Session that the MB-SMF gave no Binding Indication for is not given a Routing Binding Indication. */
static bool test_dd7eba51b822_session_without_a_binding_has_no_routing_binding(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    ogs_sbi_message_t *message = __create_response(NULL);

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);
    ROUTING_NONE(__update_routing_binding(session));
    ROUTING_NONE(__remove_routing_binding(session));

    __free_response(message);
    _mbs_session_delete(session);
    return true;
}

/*
 * Case dd7eba51b822: the Binding Indication that a response gives for the resource replaces the one that is held, and a response that gives none
 * leaves it as it is.
 * Basis: TS 29.500 V19.7.1 clause 6.12.1: “Once a binding indication has been received for a particular resource or scope, the absence of a binding indication for the same resource or scope in a subsequent request/response message shall be interpreted as meaning that the earlier received binding indication for that resource or scope has not changed, unless specified otherwise in the rest of the specification (see scenarios with NF service producer or consumer change further down, and clause 6.12.4 for inter-AMF mobility scenarios).”
 */
static bool test_dd7eba51b822_session_binding_is_replaced_by_a_new_one_and_kept_without_one(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    ogs_sbi_message_t *message = __create_response(UT_BINDING_A);

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_A);

    /* an answer to an Update without a Binding Indication: the one held has not changed */
    __session_patched(session, NULL);
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_A);

    /* an answer to an Update with one: it is the one that is sent from then on */
    __session_patched(session, UT_BINDING_B);
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_B);
    ROUTING_IS(__remove_routing_binding(session), UT_BINDING_B);

    /* a Binding Indication that is for a callback (it has a scope), or that lacks what its binding level needs, is no binding for the resource */
    __session_patched(session, "bl=nf-set; nfset=other.smfset.5gc.mnc012.mcc345; scope=callback");
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_B);
    __session_patched(session, "bl=nf-instance; nfset=other.smfset.5gc.mnc012.mcc345");
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_B);

    __free_response(message);
    _mbs_session_delete(session);
    return true;
}

/*
 * Case dd7eba51b822: a resource that the Binding Indication says is bound exclusively to one NF service instance is addressed without a Routing
 * Binding Indication.
 * Basis: TS 29.500 V19.7.1 clause 5.2.3.2.6: “Subsequently, when sending further requests targeting a resource with no-redundancy, the HTTP client shall not include any routing binding indication in the request message (to prevent the SCP from performing any reselection).”
 */
static bool test_dd7eba51b822_session_bound_exclusively_has_no_routing_binding(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    ogs_sbi_message_t *message = __create_response(UT_BINDING_A);

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_A);

    __session_patched(session, UT_BINDING_NO_REDUNDANCY);
    ROUTING_NONE(__update_routing_binding(session));
    ROUTING_NONE(__remove_routing_binding(session));

    __free_response(message);
    _mbs_session_delete(session);
    return true;
}

/*
 * Case dd7eba51b822: where the NF service producer changes, the consumer deletes the Binding Indication of the old producer for the resource and
 * replaces it by any new one. The Create that makes the session again, at the MB-SMF that is found for it now, is such a response.
 * Basis: TS 29.500 V19.7.1 clause 6.12.1: “In scenarios with NF service producer change (e.g. V-SMF or I-SMF change), the NF service consumer (e.g. AMF) shall delete any earlier binding indication received from the old NF service producer (e.g. old V-SMF/I-SMF) for the producer's resource (e.g. SM context resource) and replace it by any new binding indication possibly received from the new NF service producer (e.g. new V-SMF/I-SMF).”
 */
static bool test_dd7eba51b822_session_created_again_drops_the_binding_of_the_old_mb_smf(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    ogs_sbi_message_t *first = __create_response(UT_BINDING_A);
    ogs_sbi_message_t *again = __create_response(NULL);
    ogs_sbi_message_t *again_bound = __create_response(UT_BINDING_B);

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(first, session), OGS_OK);
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_A);

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(again, session), OGS_OK);
    ROUTING_NONE(__update_routing_binding(session));

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(again_bound, session), OGS_OK);
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_B);

    __free_response(first);
    __free_response(again);
    __free_response(again_bound);
    _mbs_session_delete(session);
    return true;
}

/* A subscription of a session, waiting for the answer of the MB-SMF to its creation */
static _priv_mbs_status_subscription_t *__new_subscription(_priv_mbs_session_t *session, const char *correlation_id)
{
    _priv_mbs_status_subscription_t *subsc = ogs_calloc(1, sizeof(*subsc));

    subsc->flags = MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS;
    subsc->correlation_id = ogs_strdup(correlation_id);
    subsc->session = session;
    subsc->cache = ogs_calloc(1, sizeof(*subsc->cache));
    subsc->cache->notif_url = ogs_strdup("http://127.0.0.1:7777/n/1");
    subsc->cache->notif_server = (ogs_sbi_server_t*)subsc;
    ogs_list_add(&session->new_subscriptions, subsc);
    return subsc;
}

static void __free_subscription(_priv_mbs_status_subscription_t *subsc)
{
    if (subsc->correlation_id) ogs_free(subsc->correlation_id);
    if (subsc->id) ogs_free(subsc->id);
    if (subsc->routing_binding) ogs_free(subsc->routing_binding);
    if (subsc->cache->notif_url) ogs_free(subsc->cache->notif_url);
    ogs_free(subsc->cache);
    ogs_free(subsc);
}

/* The 201 of the MB-SMF to the creation of the subscription: its Location and the 3gpp-Sbi-Binding header (NULL for none) are in the HTTP headers, and the
 * Location is in the parsed message as well where @p location_in_message is set */
static void __subscription_created(_priv_mbs_session_t *session, const char *correlation_id, const char *binding, const char *location,
                                   bool location_in_message)
{
    ogs_sbi_message_t message;
    ogs_sbi_response_t *response = ogs_sbi_response_new();
    char *body = ogs_msprintf("{\"subscription\":{\"mbsSessionId\":{\"tmgi\":{\"mbsServiceId\":\"000042\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}},"
                              "\"eventList\":[{\"eventType\":\"BROADCAST_DELIVERY_STATUS\"}],\"notifyUri\":\"http://127.0.0.1:7777/n/1\",\"notifyCorrelationId\":\"%s\"},"
                              "\"eventList\":{\"eventReportList\":[{\"eventType\":\"BROADCAST_DELIVERY_STATUS\",\"timeStamp\":\"2026-12-29T10:00:00Z\"}]}}",
                              correlation_id);

    memset(&message, 0, sizeof(message));
    response->status = OGS_SBI_HTTP_STATUS_CREATED;
    response->http.content = body;
    response->http.content_length = strlen(body);
    message.res_status = OGS_SBI_HTTP_STATUS_CREATED;
    if (location) {
        if (location_in_message) message.http.location = ogs_strdup(location);
        ogs_sbi_header_set(response->http.headers, OGS_SBI_LOCATION, location);
    }
    if (binding) ogs_sbi_header_set(response->http.headers, OGS_SBI_CUSTOM_BINDING, binding);

    _nmbsmf_mbs_session_subscription_response(session, &message, response);

    if (message.http.location) ogs_free(message.http.location);
    ogs_sbi_response_free(response);
}

/*
 * Case dd7eba51b822: the Binding Indication that the MB-SMF gives in the response that creates a status subscription is for the subscription, and
 * the requests that target it (its update and its deletion) carry it as the Routing Binding Indication. The one of the session is another resource's.
 * Basis: TS 29.500 V19.7.1 clause 6.12.1: “service response creating an implicit or explicit subscription or updating a subscription, or as part of a notification request, to be used for subsequent operations on the subscription (see clause 4.17.12.4 of TS 23.502 [4]);”
 */
static bool test_dd7eba51b822_subscription_requests_carry_the_binding_of_the_subscription(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    ogs_sbi_message_t *message = __create_response(UT_BINDING_A);
    _priv_mbs_status_subscription_t *subsc = __new_subscription(session, "corr-1");
    ogs_sbi_request_t *request;

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);

    __subscription_created(session, "corr-1", UT_BINDING_B, UT_SUBSCRIPTION_LOCATION, true);
    UT_STR_EQUAL(subsc->id, "sub-4");

    request = _nmbsmf_mbs_session_build_status_subscription_update((void*)session, (void*)subsc);
    UT_PTR_NOT_NULL(request);
    UT_STR_EQUAL(__routing_binding(request), UT_BINDING_B);
    ogs_sbi_request_free(request);
    request = _nmbsmf_mbs_session_build_status_subscription_delete((void*)session, (void*)subsc);
    UT_PTR_NOT_NULL(request);
    UT_STR_EQUAL(__routing_binding(request), UT_BINDING_B);
    ogs_sbi_request_free(request);

    /* the session keeps its own */
    ROUTING_IS(__update_routing_binding(session), UT_BINDING_A);

    ogs_hash_set(session->active_subscriptions, subsc->id, OGS_HASH_KEY_STRING, NULL);
    __free_subscription(subsc);
    __free_response(message);
    _mbs_session_delete(session);
    return true;
}

/*
 * Case dd7eba51b822: the library gets the answer to the creation of a status subscription with its headers only: the Location of the new subscription
 * and the Binding Indication are in the HTTP headers of the response, and the consumer reads them there.
 * Basis: TS 29.500 V19.7.1 clause 6.12.1: “A service response may convey a Binding Indication for a resource using a 3gpp-Sbi-Binding header.”
 */
static bool test_dd7eba51b822_subscription_binding_is_read_from_the_headers_of_the_answer(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    ogs_sbi_message_t *message = __create_response(NULL);
    _priv_mbs_status_subscription_t *subsc = __new_subscription(session, "corr-2");
    ogs_sbi_request_t *request;

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);

    __subscription_created(session, "corr-2", UT_BINDING_B, UT_SUBSCRIPTION_LOCATION, false);
    UT_PTR_NOT_NULL(subsc->id);
    request = _nmbsmf_mbs_session_build_status_subscription_delete((void*)session, (void*)subsc);
    UT_PTR_NOT_NULL(request);
    UT_STR_EQUAL(__routing_binding(request), UT_BINDING_B);
    ogs_sbi_request_free(request);

    ogs_hash_set(session->active_subscriptions, subsc->id, OGS_HASH_KEY_STRING, NULL);
    __free_subscription(subsc);
    __free_response(message);
    _mbs_session_delete(session);
    return true;
}

static mb_smf_sc_mbs_context_t *__new_context(void)
{
    cJSON *json = cJSON_Parse(UT_TMGI_SESSION_ID);
    OpenAPI_mbs_session_id_t *session_id = OpenAPI_mbs_session_id_parseFromJSON(json);
    mb_smf_sc_mbs_context_t *context = mb_smf_sc_mbs_context_new(session_id, NULL);

    cJSON_Delete(json);
    OpenAPI_mbs_session_id_free(session_id);
    ut_sent_clear();
    return context;
}

static ogs_sbi_response_t *__context_response(int status, const char *body, const char *location, const char *binding)
{
    ogs_sbi_response_t *response = ogs_sbi_response_new();

    response->status = status;
    if (body) {
        response->http.content = ogs_strdup(body);
        response->http.content_length = strlen(body);
    }
    if (location) ogs_sbi_header_set(response->http.headers, OGS_SBI_LOCATION, location);
    if (binding) ogs_sbi_header_set(response->http.headers, OGS_SBI_CUSTOM_BINDING, binding);
    return response;
}

#define UT_CONTEXT_SUBSCRIPTION_BODY \
    "\"nfcInstanceId\":\"7c3c2a4c-0000-4000-8000-000000000001\",\"mbsSessionId\":" UT_TMGI_SESSION_ID \
    ",\"eventList\":[{\"eventType\":\"QOS_INFO\"}],\"notifyUri\":\"http://192.0.2.10:9000/notify/1\""

/* The answer of the MB-SMF to the request that the library sent last, and the request is forgotten */
static void __context_answered(_priv_mbs_context_t *priv, int status, const char *body, const char *location, const char *binding)
{
    ogs_sbi_response_t *response = __context_response(status, body, location, binding);

    _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), response);
    ogs_sbi_response_free(response);
    ut_sent_clear();
}

/*
 * Case dd7eba51b822: the subscription of an MBS session context that the MB-SMF created is a resource of the MB-SMF with a Binding Indication of its
 * own: the requests of the consumer that modify it and that delete it carry it as the Routing Binding Indication, and a response that modifies it
 * can give another.
 * Basis: TS 29.500 V19.7.1 clause 6.12.2: “The NF Service Consumer shall store the Binding Indication received from the NF Service Producer and include it in a 3gpp-Sbi-Routing-Binding header in subsequent related service requests targeting the NF Service Resource.”
 */
static bool test_dd7eba51b822_context_subscription_requests_carry_the_binding(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context();
    _priv_mbs_context_t *priv = _priv_mbs_context_from_public(context);

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENTS_SMF, 0, 0, 0, "http://192.0.2.10:9000/notify/1",
                                                 NULL, NULL, NULL, NULL));
    UT_PTR_NULL(__routing_binding(ut_sent_request(0)));
    __context_answered(priv, 201, "{\"subscription\":{" UT_CONTEXT_SUBSCRIPTION_BODY "}}", UT_CONTEXT_SUBSCRIPTION_LOCATION, UT_BINDING_A);

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscription_modify(context, 0, 0, 1796126400, NULL, NULL, NULL));
    UT_STR_EQUAL(__routing_binding(ut_sent_request(0)), UT_BINDING_A);
    /* the answer that gives none leaves the one held */
    __context_answered(priv, 200, "{" UT_CONTEXT_SUBSCRIPTION_BODY ",\"expiryTime\":\"2026-12-01T12:00:00Z\"}", NULL, NULL);

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscription_modify(context, 0, 0, 1796130000, NULL, NULL, NULL));
    UT_STR_EQUAL(__routing_binding(ut_sent_request(0)), UT_BINDING_A);
    /* the answer that gives one replaces it */
    __context_answered(priv, 200, "{" UT_CONTEXT_SUBSCRIPTION_BODY ",\"expiryTime\":\"2026-12-01T13:00:00Z\"}", NULL, UT_BINDING_B);

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_unsubscribe(context, NULL, NULL));
    UT_STR_EQUAL(__routing_binding(ut_sent_request(0)), UT_BINDING_B);
    __context_answered(priv, 204, NULL, NULL, NULL);

    /* the subscription that is made again after the deletion is another resource: it starts with what its own answer says */
    UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENTS_SMF, 0, 0, 0, "http://192.0.2.10:9000/notify/1",
                                                 NULL, NULL, NULL, NULL));
    __context_answered(priv, 201, "{\"subscription\":{" UT_CONTEXT_SUBSCRIPTION_BODY "}}", UT_CONTEXT_SUBSCRIPTION_LOCATION, NULL);
    UT_BOOL_TRUE(mb_smf_sc_mbs_context_unsubscribe(context, NULL, NULL));
    UT_PTR_NULL(__routing_binding(ut_sent_request(0)));
    ut_sent_clear();

    mb_smf_sc_mbs_context_free(context);
    return true;
}

/* A TmgiAllocated answer of the MB-SMF for the TMGI of the given MBS Service ID, with the 3gpp-Sbi-Binding header given (NULL for none) */
static void __tmgi_allocated(const char *mbs_service_id, const char *binding)
{
    OpenAPI_list_t *tmgi_list = OpenAPI_list_create();
    OpenAPI_tmgi_allocated_t *allocated;
    ogs_sbi_message_t message;

    OpenAPI_list_add(tmgi_list, OpenAPI_tmgi_create(ogs_strdup(mbs_service_id), OpenAPI_plmn_id_create(ogs_strdup("262"), ogs_strdup("01"))));
    allocated = OpenAPI_tmgi_allocated_create(tmgi_list, NULL, NULL);
    memset(&message, 0, sizeof(message));
    message.res_status = OGS_SBI_HTTP_STATUS_CREATED;
    message.TmgiAllocated = allocated;
    message.http.custom.binding = (char *)binding;
    _nmbsmf_tmgi_allocated(NULL, &message);
    OpenAPI_tmgi_allocated_free(allocated);
}

/* The value of the 3gpp-Sbi-Routing-Binding header of the request that deallocates the TMGIs of the list now */
static const char *__tmgi_remove_routing_binding(ogs_list_t *tmgis)
{
    static char value[256];
    ogs_sbi_request_t *request = _nmbsmf_tmgi_build_remove(tmgis, NULL);
    const char *header = __routing_binding(request);

    value[0] = '\0';
    if (header) snprintf(value, sizeof(value), "%s", header);
    if (request) ogs_sbi_request_free(request);
    return header ? value : NULL;
}

/*
 * Case dd7eba51b822: the Binding Indication that the MB-SMF gives in the response that allocates a TMGI is for that TMGI, and the request that
 * deallocates it carries it as the Routing Binding Indication. The Nmbsmf_TMGI API has the TMGI collection as its only resource, so the request is
 * about one TMGI or more: it carries the binding that every TMGI it names has, and none where they differ.
 * Basis: TS 29.500 V19.7.1 clause 6.12.2: “The NF Service Consumer shall store the Binding Indication received from the NF Service Producer and include it in a 3gpp-Sbi-Routing-Binding header in subsequent related service requests targeting the NF Service Resource.”
 */
static bool test_dd7eba51b822_tmgi_deallocation_carries_the_binding_of_the_tmgi(unit_test_ctx *ctx)
{
    _priv_tmgi_t *first = _tmgi_create(NULL, NULL);
    _priv_tmgi_t *second = _tmgi_create(NULL, NULL);
    _priv_tmgi_t *third = _tmgi_create(NULL, NULL);
    ogs_list_t only_first = {}, first_and_second = {}, first_and_third = {};

    UT_BOOL_TRUE(_context_add_tmgi(first));
    ogs_list_add(&only_first, first);
    ROUTING_NONE(__tmgi_remove_routing_binding(&only_first));

    __tmgi_allocated("0a1b2c", UT_BINDING_A);
    UT_BOOL_TRUE(first->allocated);
    ROUTING_IS(__tmgi_remove_routing_binding(&only_first), UT_BINDING_A);

    /* a second and a third TMGI, bound to the other MB-SMF and to the same one as the first */
    UT_BOOL_TRUE(_context_add_tmgi(second));
    UT_BOOL_TRUE(_context_add_tmgi(third));
    __tmgi_allocated("0a1b2d", UT_BINDING_B);
    __tmgi_allocated("0a1b2e", UT_BINDING_A);
    UT_BOOL_TRUE(second->allocated);
    UT_BOOL_TRUE(third->allocated);
    ogs_list_remove(&only_first, first);

    ogs_list_add(&first_and_second, first);
    ogs_list_add(&first_and_second, second);
    ROUTING_NONE(__tmgi_remove_routing_binding(&first_and_second));
    ogs_list_remove(&first_and_second, first);
    ROUTING_IS(__tmgi_remove_routing_binding(&first_and_second), UT_BINDING_B);
    ogs_list_remove(&first_and_second, second);

    ogs_list_add(&first_and_third, first);
    ogs_list_add(&first_and_third, third);
    ROUTING_IS(__tmgi_remove_routing_binding(&first_and_third), UT_BINDING_A);

    /* the answer to the refresh of the first TMGI that gives no Binding Indication leaves the one held, one that gives another replaces it */
    __tmgi_allocated("0a1b2c", NULL);
    ROUTING_IS(__tmgi_remove_routing_binding(&first_and_third), UT_BINDING_A);
    __tmgi_allocated("0a1b2c", UT_BINDING_B);
    ROUTING_NONE(__tmgi_remove_routing_binding(&first_and_third));

    ogs_list_remove(&first_and_third, first);
    ogs_list_remove(&first_and_third, third);
    _tmgi_free(first);
    _tmgi_free(second);
    _tmgi_free(third);
    return true;
}

static const unit_test_t test_dd7eba51b822_session_requests_carry_the_binding_of_the_mb_smf_desc = {
    .name = "nmbsmf-mbs-session: case dd7eba51b822 the Update and the Release of a session carry the Binding Indication of its Create response as the Routing Binding Indication",
    .fn = test_dd7eba51b822_session_requests_carry_the_binding_of_the_mb_smf
};

static const unit_test_t test_dd7eba51b822_session_without_a_binding_has_no_routing_binding_desc = {
    .name = "nmbsmf-mbs-session: case dd7eba51b822 a session that the MB-SMF gave no Binding Indication for has no Routing Binding Indication",
    .fn = test_dd7eba51b822_session_without_a_binding_has_no_routing_binding
};

static const unit_test_t test_dd7eba51b822_session_binding_is_replaced_by_a_new_one_and_kept_without_one_desc = {
    .name = "nmbsmf-mbs-session: case dd7eba51b822 a new Binding Indication replaces the held one and an answer without one leaves it",
    .fn = test_dd7eba51b822_session_binding_is_replaced_by_a_new_one_and_kept_without_one
};

static const unit_test_t test_dd7eba51b822_session_bound_exclusively_has_no_routing_binding_desc = {
    .name = "nmbsmf-mbs-session: case dd7eba51b822 a session bound exclusively to one NF service instance has no Routing Binding Indication",
    .fn = test_dd7eba51b822_session_bound_exclusively_has_no_routing_binding
};

static const unit_test_t test_dd7eba51b822_session_created_again_drops_the_binding_of_the_old_mb_smf_desc = {
    .name = "nmbsmf-mbs-session: case dd7eba51b822 the session created again drops the Binding Indication of the old MB-SMF",
    .fn = test_dd7eba51b822_session_created_again_drops_the_binding_of_the_old_mb_smf
};

static const unit_test_t test_dd7eba51b822_subscription_requests_carry_the_binding_of_the_subscription_desc = {
    .name = "nmbsmf-mbs-session: case dd7eba51b822 the update and the deletion of a status subscription carry its Binding Indication",
    .fn = test_dd7eba51b822_subscription_requests_carry_the_binding_of_the_subscription
};

static const unit_test_t test_dd7eba51b822_subscription_binding_is_read_from_the_headers_of_the_answer_desc = {
    .name = "nmbsmf-mbs-session: case dd7eba51b822 the Location and the Binding Indication of the answer to a status subscription are read from its headers",
    .fn = test_dd7eba51b822_subscription_binding_is_read_from_the_headers_of_the_answer
};

static const unit_test_t test_dd7eba51b822_context_subscription_requests_carry_the_binding_desc = {
    .name = "nmbsmf-mbs-context: case dd7eba51b822 the modification and the deletion of a context subscription carry its Binding Indication",
    .fn = test_dd7eba51b822_context_subscription_requests_carry_the_binding
};

static const unit_test_t test_dd7eba51b822_tmgi_deallocation_carries_the_binding_of_the_tmgi_desc = {
    .name = "nmbsmf-tmgi: case dd7eba51b822 the deallocation of a TMGI carries its Binding Indication",
    .fn = test_dd7eba51b822_tmgi_deallocation_carries_the_binding_of_the_tmgi
};

__attribute__ ((constructor))
static void _init_session_binding_indication_fn()
{
    register_unit_test(&test_dd7eba51b822_session_requests_carry_the_binding_of_the_mb_smf_desc);
    register_unit_test(&test_dd7eba51b822_session_without_a_binding_has_no_routing_binding_desc);
    register_unit_test(&test_dd7eba51b822_session_binding_is_replaced_by_a_new_one_and_kept_without_one_desc);
    register_unit_test(&test_dd7eba51b822_session_bound_exclusively_has_no_routing_binding_desc);
    register_unit_test(&test_dd7eba51b822_session_created_again_drops_the_binding_of_the_old_mb_smf_desc);
    register_unit_test(&test_dd7eba51b822_subscription_requests_carry_the_binding_of_the_subscription_desc);
    register_unit_test(&test_dd7eba51b822_context_subscription_requests_carry_the_binding_desc);
    register_unit_test(&test_dd7eba51b822_tmgi_deallocation_carries_the_binding_of_the_tmgi_desc);
    register_unit_test(&test_dd7eba51b822_subscription_binding_is_read_from_the_headers_of_the_answer_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
