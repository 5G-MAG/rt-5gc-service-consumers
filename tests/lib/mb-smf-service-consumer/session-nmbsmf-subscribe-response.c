/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * What the consumer does with the 201 Created answer to the StatusSubscribe request, which the real MB-SMF gives. It was found by
 * running the MBSF against the MB-SMF of Open5GS: the consumer closed with a segmentation fault on the answer.
 * Basis: 3GPP TS 29.532 V19.3.0, clauses 5.3.2.6.2 and 6.2.3.4.3.1.
 * Baseline: TS 29.532 V19.3.0
 */
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/mbs_session_event_report.h"

#include "context.h"
#include "priv_mbs-session.h"
#include "priv_mbs-status-subscription.h"
#include "priv_tmgi.h"
#include "ssm-addr.h"
#include "nmbsmf-mbs-session-build.h"
#include "nmbsmf-mbs-session-handle.h"

#include "real-session-seams.h"
#include "unit-test.h"

#include "real-session-seams.h"
#include "unit-test.h"

#define UT_SUBSC_LOCATION "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/subscriptions/7a1c"
#define UT_SUBSC_ID "7a1c"
#define UT_CORRELATION_ID "corr-1"

/* A multicast MBS session of a consumer, identified by an SSM and by a TMGI. */
static _priv_mbs_session_t *__new_session(void)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    _priv_tmgi_t *tmgi = _tmgi_create(NULL, NULL);
    struct in_addr source, dest;

    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = false;
    inet_pton(AF_INET, "10.0.0.1", &source);
    inet_pton(AF_INET, "232.1.1.1", &dest);
    session->session.ssm = ogs_calloc(1, sizeof(*session->session.ssm));
    session->session.ssm->family = AF_INET;
    session->session.ssm->source.ipv4 = source;
    session->session.ssm->dest_mc.ipv4 = dest;
    _tmgi_set_mbs_service_id(tmgi, "00A1B2");
    _tmgi_set_plmn(tmgi, 262, 1);
    session->session.tmgi = _priv_tmgi_to_public(tmgi);
    return session;
}

static void __delete_session(_priv_mbs_session_t *session)
{
    /* the TMGI of this test is the application's: it is not freed with the session */
    if (session->session.tmgi) {
        _tmgi_free(_priv_tmgi_from_public(session->session.tmgi));
        session->session.tmgi = NULL;
        session->session.tmgi_req = false;
    }
    _mbs_session_delete(session);
}

/* What the callback of the subscription was told */
static struct {
    int calls;
    int event_type;
    int delivery_status;
} __notified;

static void __notification_cb(const mb_smf_sc_mbs_status_notification_result_t *result, void *data)
{
    (void)data;
    __notified.calls++;
    __notified.event_type = result->event_type;
    __notified.delivery_status = result->broadcast_delivery_status;
}

/* The answer of the MB-SMF to the POST of the subscription, as the HTTP client of the SBI hands it over. */
static ogs_sbi_response_t *__status_subscribe_response(const char *location, const char *body)
{
    ogs_sbi_response_t *response = ogs_sbi_response_new();

    /* The client of the SBI puts the method and the URI of the request in the header of the answer. */
    response->h.method = ogs_strdup(OGS_SBI_HTTP_METHOD_POST);
    response->h.uri = ogs_strdup("http://192.0.2.1:7777/" OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION "/" OGS_SBI_API_V1
                                 "/" OGS_SBI_RESOURCE_NAME_MBS_SESSIONS "/" OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS);
    response->status = OGS_SBI_HTTP_STATUS_CREATED;
    if (location) ogs_sbi_header_set(response->http.headers, OGS_SBI_LOCATION, location);
    if (body) {
        response->http.content = ogs_strdup(body);
        response->http.content_length = strlen(body);
    }
    return response;
}

#define UT_SUBSCRIPTION \
    "\"subscription\":{\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"}," \
    "\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}}," \
    "\"eventList\":[{\"eventType\":\"BROADCAST_DELIVERY_STATUS\"}],\"notifyUri\":\"http://192.0.2.10:9000/notify/1\"," \
    "\"notifyCorrelationId\":\"" UT_CORRELATION_ID "\"}"

/* The consumer as the application leaves it: one subscription that is waiting for the answer to its POST. */
static void __wait_for_answer(_priv_mbs_session_t *session, _priv_mbs_status_subscription_t *subsc)
{
    memset(subsc, 0, sizeof(*subsc));
    subsc->flags = MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS;
    subsc->correlation_id = (char*)UT_CORRELATION_ID;
    subsc->session = session;
    subsc->callback = __notification_cb;
    ogs_list_add(&session->new_subscriptions, subsc);
    memset(&__notified, 0, sizeof(__notified));
}

/* The subscription is not the library's to free here: it goes out of the session before the session is deleted. */
static void __forget_subscription(_priv_mbs_session_t *session, _priv_mbs_status_subscription_t *subsc)
{
    _priv_mbs_status_subscription_t *node, *next;

    ogs_list_for_each_safe(&session->new_subscriptions, next, node) {
        if (node == subsc) ogs_list_remove(&session->new_subscriptions, node);
    }
    if (session->active_subscriptions && subsc->id) {
        ogs_hash_set(session->active_subscriptions, subsc->id, OGS_HASH_KEY_STRING, NULL);
    }
    if (subsc->id) ogs_free(subsc->id);
    subsc->id = NULL;
}

/* The message of the answer the way the event handler of the library has it when it reaches the subscription response: the
 * header was parsed and the body was not. */
static void __header_of(ogs_sbi_message_t *message, ogs_sbi_response_t *response)
{
    memset(message, 0, sizeof(*message));
    ogs_sbi_parse_header(message, &response->h);
}

/*
 * The MB-SMF answers the subscription with 201 Created, the Location header holding the URI of the subscription, and the
 * representation of the subscription with its event reports. The consumer takes the identifier of the subscription from the
 * Location header, as it is in the answer, and tells the application about the reports.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.6.2: “The "Location" header shall be present and shall contain the URI of the created resource.”
 * Basis: TS 29.532 V19.3.0 clause 6.2.3.4.3.1: “Contains the URI of the newly created resource, according to the structure: {apiRoot}/nmbsmf-mbssession/<apiVersion>/mbs-sessions/subscriptions/{subscriptionId}”
 */
static bool test_d2_status_subscribe_201_gives_the_subscription_its_identifier(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    _priv_mbs_status_subscription_t subsc;
    ogs_sbi_message_t message;
    ogs_sbi_response_t *response = __status_subscribe_response(UT_SUBSC_LOCATION,
            "{" UT_SUBSCRIPTION ",\"eventList\":{\"eventReportList\":[{\"eventType\":\"BROADCAST_DELIVERY_STATUS\","
            "\"broadcastDelStatus\":\"STARTED\"}]}}");

    __wait_for_answer(session, &subsc);
    __header_of(&message, response);

    _nmbsmf_mbs_session_subscription_response(session, &message, response);

    UT_PTR_NOT_NULL(subsc.id);
    UT_STR_EQUAL(subsc.id, UT_SUBSC_ID);
    UT_BOOL_TRUE(_mbs_session_find_active_subscription(session, UT_SUBSC_ID) == &subsc);
    UT_BOOL_TRUE(ogs_list_empty(&session->new_subscriptions));
    UT_INT_EQUAL(__notified.calls, 1);
    UT_INT_EQUAL(__notified.event_type, MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS);
    UT_INT_EQUAL(__notified.delivery_status, BROADCAST_DELIVERY_STARTED);

    __forget_subscription(session, &subsc);
    ogs_sbi_message_free(&message);
    ogs_sbi_response_free(response);
    __delete_session(session);
    return true;
}

/*
 * The event reports are optional in the answer, so an answer without them is a complete one: the subscription is established
 * and no notification is made.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.6.2: “The POST response may also contain:”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.6.2: “- a list of event reports, if corresponding information is available.”
 */
static bool test_d2_status_subscribe_201_without_event_reports(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    _priv_mbs_status_subscription_t subsc;
    ogs_sbi_message_t message;
    ogs_sbi_response_t *response = __status_subscribe_response(UT_SUBSC_LOCATION, "{" UT_SUBSCRIPTION "}");

    __wait_for_answer(session, &subsc);
    __header_of(&message, response);

    _nmbsmf_mbs_session_subscription_response(session, &message, response);

    UT_PTR_NOT_NULL(subsc.id);
    UT_STR_EQUAL(subsc.id, UT_SUBSC_ID);
    UT_BOOL_TRUE(_mbs_session_find_active_subscription(session, UT_SUBSC_ID) == &subsc);
    UT_INT_EQUAL(__notified.calls, 0);

    __forget_subscription(session, &subsc);
    ogs_sbi_message_free(&message);
    ogs_sbi_response_free(response);
    __delete_session(session);
    return true;
}

/*
 * An answer that does not carry the Location header gives the consumer no identifier to address the subscription by, so the
 * subscription is not taken as established, and the consumer goes on running (implementation choice, the specification
 * does not say what the consumer does with an answer that breaks the shall).
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.6.2: “The "Location" header shall be present and shall contain the URI of the created resource.”
 */
static bool test_d2_status_subscribe_201_without_location(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    _priv_mbs_status_subscription_t subsc;
    ogs_sbi_message_t message;
    ogs_sbi_response_t *response = __status_subscribe_response(NULL, "{" UT_SUBSCRIPTION "}");

    __wait_for_answer(session, &subsc);
    __header_of(&message, response);

    _nmbsmf_mbs_session_subscription_response(session, &message, response);

    UT_PTR_NULL(subsc.id);
    UT_BOOL_FALSE(ogs_list_empty(&session->new_subscriptions));
    UT_BOOL_TRUE(_mbs_session_find_active_subscription(session, UT_SUBSC_ID) == NULL);
    UT_INT_EQUAL(__notified.calls, 0);

    __forget_subscription(session, &subsc);
    ogs_sbi_message_free(&message);
    ogs_sbi_response_free(response);
    __delete_session(session);
    return true;
}

static const unit_test_t test_d2_status_subscribe_201_gives_the_subscription_its_identifier_desc = {
    .name = "wire: the 201 answer to StatusSubscribe gives the subscription the identifier of its Location header",
    .fn = test_d2_status_subscribe_201_gives_the_subscription_its_identifier
};

static const unit_test_t test_d2_status_subscribe_201_without_event_reports_desc = {
    .name = "wire: the 201 answer to StatusSubscribe without event reports establishes the subscription",
    .fn = test_d2_status_subscribe_201_without_event_reports
};

static const unit_test_t test_d2_status_subscribe_201_without_location_desc = {
    .name = "wire: the 201 answer to StatusSubscribe without Location does not establish the subscription",
    .fn = test_d2_status_subscribe_201_without_location
};

__attribute__ ((constructor))
static void _init_session_nmbsmf_subscribe_response_tests()
{
    /* last: against a library that reads the Location header of a message that was not parsed in full it is a crash */
    register_unit_test(&test_d2_status_subscribe_201_without_location_desc);
    register_unit_test(&test_d2_status_subscribe_201_without_event_reports_desc);
    register_unit_test(&test_d2_status_subscribe_201_gives_the_subscription_its_identifier_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
