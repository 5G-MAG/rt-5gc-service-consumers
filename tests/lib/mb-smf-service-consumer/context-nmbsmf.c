/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The MBS session context operations of an NF Service Consumer such as the SMF, run on the library sources as they are:
 * what the library sends for ContextUpdate, ContextStatusSubscribe and ContextStatusUnSubscribe, what it makes of the
 * answers of the MB-SMF, and how it takes a ContextStatusNotify.
 * Basis: 3GPP TS 29.532 V19.3.0, clauses 5.3.2.5, 5.3.2.9, 5.3.2.10 and 5.3.2.11.
 * Baseline: TS 29.532 V19.3.0, TS 29.274 V19.6.0, TS 29.500 V19.7.1
 */
#include <arpa/inet.h>
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-crypt.h"
#include "ogs-sbi.h"

#include "nmbsmf-mbs-context-handle.h"
#include "priv_mbs-context.h"

#include "real-session-seams.h"
#include "unit-test.h"

#define UT_LOCATION "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/contexts/subscriptions/sub-77"
#define UT_TMGI_SESSION_ID "{\"tmgi\":{\"mbsServiceId\":\"000042\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}}"

/* What the callbacks saw */
static struct {
    int calls;
    int result;
    bool has_update_result;
    bool has_ll_ssm;
    bool has_c_teid;
    uint32_t c_teid;
    char cause[64];
    bool has_rsp_data;
    mb_smf_sc_mbs_context_t *context;
    void *data;
} __seen;

static int __notified;
static int __notified_types[8];
static int __token;

static void __reset(void)
{
    memset(&__seen, 0, sizeof(__seen));
    __notified = 0;
    memset(__notified_types, 0, sizeof(__notified_types));
    ut_sent_clear();
}

static void __note_problem(const OpenAPI_problem_details_t *problem)
{
    __seen.cause[0] = '\0';
    if (problem && problem->cause) snprintf(__seen.cause, sizeof(__seen.cause), "%s", problem->cause);
}

static void __update_cb(mb_smf_sc_mbs_context_t *context, int result, const mb_smf_sc_mbs_context_update_result_t *update_result,
                        const OpenAPI_problem_details_t *problem, void *data)
{
    __seen.calls++;
    __seen.result = result;
    __seen.context = context;
    __seen.data = data;
    __seen.has_update_result = (update_result != NULL);
    if (update_result) {
        __seen.has_ll_ssm = (update_result->ll_ssm != NULL);
        __seen.has_c_teid = update_result->has_c_teid;
        __seen.c_teid = update_result->c_teid;
    }
    __note_problem(problem);
}

static void __subscription_cb(mb_smf_sc_mbs_context_t *context, int result, const OpenAPI_context_status_subscribe_rsp_data_t *rsp,
                              const OpenAPI_problem_details_t *problem, void *data)
{
    __seen.calls++;
    __seen.result = result;
    __seen.context = context;
    __seen.data = data;
    __seen.has_rsp_data = (rsp != NULL);
    __note_problem(problem);
}

static void __unsubscribe_cb(mb_smf_sc_mbs_context_t *context, int result, const OpenAPI_problem_details_t *problem, void *data)
{
    __seen.calls++;
    __seen.result = result;
    __seen.context = context;
    __seen.data = data;
    __note_problem(problem);
}

static void __notify_cb(mb_smf_sc_mbs_context_t *context, const OpenAPI_context_status_event_report_t *report, void *data)
{
    (void)context;
    (void)data;
    if (__notified < (int)(sizeof(__notified_types)/sizeof(__notified_types[0]))) __notified_types[__notified] = report->event_type;
    __notified++;
}

static mb_smf_sc_mbs_context_t *__new_context(const uint16_t *area_session_id)
{
    cJSON *json = cJSON_Parse(UT_TMGI_SESSION_ID);
    OpenAPI_mbs_session_id_t *session_id = OpenAPI_mbs_session_id_parseFromJSON(json);
    cJSON_Delete(json);
    mb_smf_sc_mbs_context_t *context = mb_smf_sc_mbs_context_new(session_id, area_session_id);
    OpenAPI_mbs_session_id_free(session_id);
    __reset();
    return context;
}

static ogs_sbi_response_t *__response(int status, const char *body, const char *location)
{
    ogs_sbi_response_t *response = ogs_sbi_response_new();
    response->status = status;
    if (body) {
        response->http.content = ogs_strdup(body);
        response->http.content_length = strlen(body);
    }
    if (location) ogs_sbi_header_set(response->http.headers, OGS_SBI_LOCATION, location);
    return response;
}

static cJSON *__sent_json(size_t n)
{
    const ogs_sbi_request_t *request = ut_sent_request(n);
    return (request && request->http.content) ? cJSON_Parse(request->http.content) : NULL;
}

static const char *__string_of(const cJSON *json, const char *name)
{
    cJSON *item = json ? cJSON_GetObjectItemCaseSensitive((cJSON*)json, name) : NULL;
    return (item && cJSON_IsString(item)) ? item->valuestring : NULL;
}

/* A subscription that the MB-SMF accepted, for the tests that follow it */
static bool __subscribed(mb_smf_sc_mbs_context_t *context, uint32_t events, uint32_t one_time, uint32_t immediate)
{
    if (!mb_smf_sc_mbs_context_subscribe(context, events, one_time, immediate, 0, "http://192.0.2.10:9000/notify/1",
                                         __notify_cb, NULL, __subscription_cb, NULL)) return false;
    ogs_sbi_response_t *response = __response(201, "{\"subscription\":{\"nfcInstanceId\":\"7c3c2a4c-0000-4000-8000-000000000001\","
            "\"mbsSessionId\":" UT_TMGI_SESSION_ID ",\"eventList\":[{\"eventType\":\"QOS_INFO\"}],\"notifyUri\":\"http://192.0.2.10:9000/notify/1\"}}",
            UT_LOCATION);
    _nmbsmf_mbs_context_answer(_priv_mbs_context_from_public(context), ut_sent_request(0), response);
    ogs_sbi_response_free(response);
    bool ok = (__seen.calls == 1 && __seen.result == OGS_DONE);
    __reset();
    return ok;
}

/*
 * The request of an SMF that starts the MBS data reception of a multicast MBS session: a POST on the update resource with
 * the NF Instance ID, the MBS Session ID and the requested action.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.5.1: “1. The NF Service Consumer shall send a POST request targeting the /mbs-sessions/contexts/update resource.”
 * Basis: TS 29.532 V19.3.0 clause 6.2.6.2.5: “This IE shall be set by an SMF. When present, this IE shall indicate whether to start or terminate MBS data reception.”
 */
static bool test_update_request(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_update(context, MBS_CONTEXT_ACTION_START, 0, NULL, NULL, __update_cb, &__token));

    UT_INT_EQUAL(ut_sent_count(), 1);
    UT_INT_EQUAL(ut_sent_service(0), OpenAPI_service_name_nmbsmf_mbssession);
    const ogs_sbi_request_t *request = ut_sent_request(0);
    UT_STR_EQUAL(request->h.method, OGS_SBI_HTTP_METHOD_POST);
    UT_STR_EQUAL(request->h.resource.component[0], "mbs-sessions");
    UT_STR_EQUAL(request->h.resource.component[1], "contexts");
    UT_STR_EQUAL(request->h.resource.component[2], "update");
    UT_STR_NULL(request->h.resource.component[3]);

    cJSON *json = __sent_json(0);
    UT_PTR_NOT_NULL(json);
    UT_STR_EQUAL(__string_of(json, "nfcInstanceId"), NF_INSTANCE_ID(ogs_sbi_self()->nf_instance));
    UT_STR_EQUAL(__string_of(json, "requestedAction"), "START");
    cJSON *session_id = cJSON_GetObjectItemCaseSensitive(json, "mbsSessionId");
    UT_PTR_NOT_NULL(session_id);
    UT_STR_EQUAL(__string_of(cJSON_GetObjectItemCaseSensitive(session_id, "tmgi"), "mbsServiceId"), "000042");
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(json, "areaSessionId"));
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(json, "dlTunnelInfo"));
    cJSON_Delete(json);

    /* a second update waits for the first one */
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_update(context, MBS_CONTEXT_ACTION_TERMINATE, 0, NULL, NULL, __update_cb, NULL));
    UT_INT_EQUAL(ut_sent_count(), 1);

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/* Terminating, and the part of a location dependent session. */
static bool test_update_request_terminate_area(unit_test_ctx *ctx)
{
    uint16_t area = 4;
    mb_smf_sc_mbs_context_t *context = __new_context(&area);

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_update(context, MBS_CONTEXT_ACTION_TERMINATE, 0, NULL, NULL, __update_cb, NULL));

    cJSON *json = __sent_json(0);
    UT_PTR_NOT_NULL(json);
    UT_STR_EQUAL(__string_of(json, "requestedAction"), "TERMINATE");
    cJSON *item = cJSON_GetObjectItemCaseSensitive(json, "areaSessionId");
    UT_PTR_NOT_NULL(item);
    UT_INT_EQUAL((int)item->valuedouble, 4);
    cJSON_Delete(json);

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/*
 * The DL GTP-U F-TEID of the UPF for unicast transport over N19mb travels as the base64 of the F-TEID information element
 * from its octet 1, with the interface type N19mb.
 * Basis: TS 29.532 V19.3.0 clause 6.2.6.2.5: “When present, it shall contain Base64-encoded characters, encoding the DL F-TEID of the UPF as specified in Figure 8.22-1 of 3GPP TS 29.274 [19] (starting from octet 1).”
 * Basis: TS 29.532 V19.3.0 clause 6.2.6.2.5: “NOTE: The SMF shall set the Interface Type in octet 5 indicating N19mb as specified in clause 8.22 of 3GPP TS 29.274 [19].”
 * Basis: TS 29.274 V19.6.0 clause 8.22: “41: N19mb UPF GTP-U interface”
 * Basis: TS 29.274 V19.6.0 clause 8.22: “Bit 8 – V4: If this bit is set to "1", then IPv4 address field exists in the F-TEID, otherwise the IPv4 address field is not present at all.”
 */
static bool __dl_tunnel_info_is(int want_len, const uint8_t *want, mb_smf_sc_mbs_context_t *context,
                                uint32_t teid, const struct in_addr *v4, const struct in6_addr *v6)
{
    uint8_t octets[64];
    __reset();
    if (!mb_smf_sc_mbs_context_update(context, MBS_CONTEXT_ACTION_START, teid, v4, v6, __update_cb, NULL)) return false;
    cJSON *json = __sent_json(0);
    const char *info = __string_of(json, "dlTunnelInfo");
    int len = info ? ogs_base64_decode_to_buffer(octets, sizeof(octets), info) : -1;
    bool ok = (len == want_len && !memcmp(octets, want, want_len));
    if (!ok) fprintf(stderr, "dlTunnelInfo %s decoded to %d octets\n", info ? info : "(none)", len);
    if (json) cJSON_Delete(json);
    /* the update is answered so that the next can go */
    _nmbsmf_mbs_context_update_response(_priv_mbs_context_from_public(context), NULL);
    return ok;
}

static bool test_update_request_dl_tunnel(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);
    struct in_addr v4;
    struct in6_addr v6;

    UT_INT_EQUAL(inet_pton(AF_INET, "10.1.2.3", &v4), 1);
    UT_INT_EQUAL(inet_pton(AF_INET6, "2001:db8::17", &v6), 1);

    /* type 87, length 9, spare and instance 0, V4 and interface type 41, TEID, IPv4 address */
    static const uint8_t only_v4[] = { 87, 0, 9, 0, 0x80 | 41, 0x01, 0x02, 0x03, 0x04, 10, 1, 2, 3 };
    UT_BOOL_TRUE(__dl_tunnel_info_is(sizeof(only_v4), only_v4, context, 0x01020304, &v4, NULL));

    /* length 21, V6 and interface type 41, TEID, IPv6 address */
    static const uint8_t only_v6[] = { 87, 0, 21, 0, 0x40 | 41, 0xde, 0xad, 0xbe, 0xef,
                                       0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x17 };
    UT_BOOL_TRUE(__dl_tunnel_info_is(sizeof(only_v6), only_v6, context, 0xdeadbeef, NULL, &v6));

    /* length 25, V4 and V6 and interface type 41, TEID, IPv4 address, IPv6 address */
    static const uint8_t both[] = { 87, 0, 25, 0, 0xc0 | 41, 0, 0, 0, 1, 10, 1, 2, 3,
                                    0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x17 };
    UT_BOOL_TRUE(__dl_tunnel_info_is(sizeof(both), both, context, 1, &v4, &v6));

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/*
 * The answer to a ContextUpdate: "200 OK" with the Low Layer SSM and the C-TEID of the MB-UPF, "204 No Content" with
 * nothing more, an error with its ProblemDetails, and no answer at all.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.5.1: “2a. On success, a "200 OK" response shall be returned, if additional information needs to be returned in the response.”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.5.1: “2b. Otherwise, the MB-SMF shall return a "204 No Content" response if no additional information needs to be returned in the response”
 * Basis: TS 29.532 V19.3.0 clause 6.2.6.2.6: “When present, it shall contain the Common TEID allocated by the MB-UPF.”
 */
static bool test_update_response(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);
    _priv_mbs_context_t *priv = _priv_mbs_context_from_public(context);
    ogs_sbi_response_t *response;

    /* 200 OK with the multicast transport address of the MB-UPF */
    UT_BOOL_TRUE(mb_smf_sc_mbs_context_update(context, MBS_CONTEXT_ACTION_START, 0, NULL, NULL, __update_cb, &__token));
    response = __response(200, "{\"llSsm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.9\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.7\"}},\"cTeid\":305419896}", NULL);
    _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), response);
    ogs_sbi_response_free(response);
    UT_INT_EQUAL(__seen.calls, 1);
    UT_INT_EQUAL(__seen.result, OGS_DONE);
    UT_BOOL_TRUE(__seen.context == context);
    UT_BOOL_TRUE(__seen.data == &__token);
    UT_BOOL_TRUE(__seen.has_update_result);
    UT_BOOL_TRUE(__seen.has_ll_ssm);
    UT_BOOL_TRUE(__seen.has_c_teid);
    UT_INT_EQUAL(__seen.c_teid, 0x12345678);

    /* 204 No Content: done, with nothing in the result */
    __reset();
    UT_BOOL_TRUE(mb_smf_sc_mbs_context_update(context, MBS_CONTEXT_ACTION_TERMINATE, 0, NULL, NULL, __update_cb, NULL));
    response = __response(204, NULL, NULL);
    _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), response);
    ogs_sbi_response_free(response);
    UT_INT_EQUAL(__seen.calls, 1);
    UT_INT_EQUAL(__seen.result, OGS_DONE);
    UT_BOOL_TRUE(__seen.has_update_result);
    UT_BOOL_FALSE(__seen.has_ll_ssm);
    UT_BOOL_FALSE(__seen.has_c_teid);

    /* an error with its cause */
    __reset();
    UT_BOOL_TRUE(mb_smf_sc_mbs_context_update(context, MBS_CONTEXT_ACTION_START, 0, NULL, NULL, __update_cb, NULL));
    response = __response(404, "{\"status\":404,\"cause\":\"UNKNOWN_MBS_SESSION\"}", NULL);
    _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), response);
    ogs_sbi_response_free(response);
    UT_INT_EQUAL(__seen.calls, 1);
    UT_INT_EQUAL(__seen.result, OGS_ERROR);
    UT_BOOL_FALSE(__seen.has_update_result);
    UT_STR_EQUAL(__seen.cause, "UNKNOWN_MBS_SESSION");

    /* no answer in time */
    __reset();
    UT_BOOL_TRUE(mb_smf_sc_mbs_context_update(context, MBS_CONTEXT_ACTION_START, 0, NULL, NULL, __update_cb, NULL));
    _nmbsmf_mbs_context_request_timed_out(priv, ut_sent_request(0));
    UT_INT_EQUAL(__seen.calls, 1);
    UT_INT_EQUAL(__seen.result, OGS_ETIMEDOUT);

    /* the update that was answered leaves room for the next, and an answer that nobody waits for is ignored */
    _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), NULL);
    UT_INT_EQUAL(__seen.calls, 1);

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/*
 * The SMF subscribes to the six events of this release with continuous reporting; the request names the consumer, the MBS
 * session, the events and the notification URI, and carries the correlation ID that notifications are found by.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.2: “In this release of the specification, the SMF shall subscribe to the "QOS_INFO", "STATUS_INFO", "SERVICE_AREA_INFO", "SESSION_RELEASE", "SECURITY_INFO" and "MULT_TRANS_ADD_CHANGE" events, with the Reporting Mode set to "Continuous event reporting".”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.2: “- Notification URI, indicating the address where to send the events notifications generated by the subscription;”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.2: “- Notification Correlation ID, indicating the correlation identity to be carried in event notifications generated by the subscription.”
 */
static bool test_subscribe_request(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);
    _priv_mbs_context_t *priv = _priv_mbs_context_from_public(context);

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENTS_SMF, 0, 0, 0, "http://192.0.2.10:9000/notify/1",
                                                 __notify_cb, NULL, __subscription_cb, &__token));

    UT_INT_EQUAL(ut_sent_count(), 1);
    const ogs_sbi_request_t *request = ut_sent_request(0);
    UT_STR_EQUAL(request->h.method, OGS_SBI_HTTP_METHOD_POST);
    UT_STR_EQUAL(request->h.resource.component[0], "mbs-sessions");
    UT_STR_EQUAL(request->h.resource.component[1], "contexts");
    UT_STR_EQUAL(request->h.resource.component[2], "subscriptions");
    UT_STR_NULL(request->h.resource.component[3]);

    cJSON *json = __sent_json(0);
    UT_PTR_NOT_NULL(json);
    cJSON *subscription = cJSON_GetObjectItemCaseSensitive(json, "subscription");
    UT_PTR_NOT_NULL(subscription);
    UT_STR_EQUAL(__string_of(subscription, "nfcInstanceId"), NF_INSTANCE_ID(ogs_sbi_self()->nf_instance));
    UT_STR_EQUAL(__string_of(subscription, "notifyUri"), "http://192.0.2.10:9000/notify/1");
    UT_STR_EQUAL(__string_of(subscription, "notifyCorrelationId"), priv->correlation_id);
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(subscription, "expiryTime"));
    UT_PTR_NOT_NULL(cJSON_GetObjectItemCaseSensitive(subscription, "mbsSessionId"));

    cJSON *events = cJSON_GetObjectItemCaseSensitive(subscription, "eventList");
    UT_PTR_NOT_NULL(events);
    UT_INT_EQUAL(cJSON_GetArraySize(events), 6);
    static const char *const want[] = { "QOS_INFO", "STATUS_INFO", "SERVICE_AREA_INFO", "SESSION_RELEASE", "MULT_TRANS_ADD_CHANGE", "SECURITY_INFO" };
    int i;
    for (i = 0; i < 6; i++) {
        cJSON *event = cJSON_GetArrayItem(events, i);
        UT_STR_EQUAL(__string_of(event, "eventType"), want[i]);
        UT_STR_EQUAL(__string_of(event, "reportingMode"), "CONTINUOUS");
        UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(event, "immediateReportInd"));
    }
    cJSON_Delete(json);

    /* refused: one waits for its answer, one without a notification URI, none of the events of the SMF, and the Nth context
     * has a correlation ID of its own */
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENTS_SMF, 0, 0, 0, "http://192.0.2.10:9000/n", NULL, NULL, NULL, NULL));
    mb_smf_sc_mbs_context_t *other = __new_context(NULL);
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_subscribe(other, MBS_CONTEXT_EVENTS_SMF, 0, 0, 0, NULL, NULL, NULL, NULL, NULL));
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_subscribe(other, 0, 0, 0, 0, "http://192.0.2.10:9000/n", NULL, NULL, NULL, NULL));
    UT_STR_NOT_NULL(_priv_mbs_context_from_public(other)->correlation_id);
    UT_BOOL_TRUE(strcmp(_priv_mbs_context_from_public(other)->correlation_id, priv->correlation_id) != 0);
    mb_smf_sc_mbs_context_free(other);

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/*
 * How each event is reported, whether its status is asked for at once, and the time up to which the subscription is wanted.
 * Case 56b189552a1f: the subscription request holds the expiry time of the subscription.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.2: “- Immediate Report Indication, to request to receive an immediate report in the response with the current event status;”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.2: “- Reporting Mode, to indicate how event shall be reported (One-time Reporting or Continuous);”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.2: “- Expiry time, indicating the time up to which the subscription is desired to be kept active and after which the subscribed events shall stop generating notifications.”
 */
static bool test_subscribe_request_event_options(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENT_QOS_INFO | MBS_CONTEXT_EVENT_STATUS_INFO,
                                                 MBS_CONTEXT_EVENT_STATUS_INFO, MBS_CONTEXT_EVENT_QOS_INFO,
                                                 1796126400 /* 2026-12-01T12:00:00Z */, "http://192.0.2.10:9000/notify/1",
                                                 NULL, NULL, NULL, NULL));

    cJSON *json = __sent_json(0);
    UT_PTR_NOT_NULL(json);
    cJSON *subscription = cJSON_GetObjectItemCaseSensitive(json, "subscription");
    UT_PTR_NOT_NULL(subscription);
    UT_STR_NOT_NULL(__string_of(subscription, "expiryTime"));
    UT_BOOL_TRUE(!strncmp(__string_of(subscription, "expiryTime"), "2026-12-01T12:00:00", 19));
    cJSON *events = cJSON_GetObjectItemCaseSensitive(subscription, "eventList");
    UT_INT_EQUAL(cJSON_GetArraySize(events), 2);
    cJSON *qos = cJSON_GetArrayItem(events, 0);
    cJSON *status = cJSON_GetArrayItem(events, 1);
    UT_STR_EQUAL(__string_of(qos, "eventType"), "QOS_INFO");
    UT_STR_EQUAL(__string_of(qos, "reportingMode"), "CONTINUOUS");
    cJSON *immediate = cJSON_GetObjectItemCaseSensitive(qos, "immediateReportInd");
    UT_PTR_NOT_NULL(immediate);
    UT_BOOL_TRUE(cJSON_IsTrue(immediate));
    UT_STR_EQUAL(__string_of(status, "eventType"), "STATUS_INFO");
    UT_STR_EQUAL(__string_of(status, "reportingMode"), "ONE_TIME");
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(status, "immediateReportInd"));
    cJSON_Delete(json);

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/*
 * The answer to the subscription: "201 Created" with the Location of the subscription, whose last part is its
 * subscriptionId, and the subscription as created; what an immediate report asked for comes with it.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.2: “2a. On success, the MB-SMF shall return a "201 Created" response, with an HTTP Location header providing the URI of the newly created resource.”
 */
static bool test_subscribe_response(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);
    _priv_mbs_context_t *priv = _priv_mbs_context_from_public(context);

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENTS_SMF, 0, MBS_CONTEXT_EVENT_STATUS_INFO, 0,
                                                 "http://192.0.2.10:9000/notify/1", __notify_cb, NULL, __subscription_cb, &__token));

    ogs_sbi_response_t *response = __response(201,
            "{\"subscription\":{\"nfcInstanceId\":\"7c3c2a4c-0000-4000-8000-000000000001\",\"mbsSessionId\":" UT_TMGI_SESSION_ID ","
            "\"eventList\":[{\"eventType\":\"STATUS_INFO\"}],\"notifyUri\":\"http://192.0.2.10:9000/notify/1\","
            "\"expiryTime\":\"2026-12-01T12:00:00Z\"},"
            "\"reportList\":[{\"eventType\":\"STATUS_INFO\",\"timeStamp\":\"2026-12-01T10:00:00Z\",\"statusInfo\":\"ACTIVE\"}]}",
            UT_LOCATION);
    _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), response);
    ogs_sbi_response_free(response);

    UT_INT_EQUAL(__seen.calls, 1);
    UT_INT_EQUAL(__seen.result, OGS_DONE);
    UT_BOOL_TRUE(__seen.has_rsp_data);
    UT_BOOL_TRUE(__seen.data == &__token);
    UT_STR_EQUAL(priv->subscription_id, "sub-77");
    UT_INT_EQUAL((long)priv->expiry_time, 1796126400); /* 2026-12-01T12:00:00Z */
    /* the status that was asked for at once is told as an event is */
    UT_INT_EQUAL(__notified, 1);
    UT_INT_EQUAL(__notified_types[0], OpenAPI_context_status_event_type_STATUS_INFO);

    /* a subscription is made once for a context */
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENTS_SMF, 0, 0, 0, "http://192.0.2.10:9000/n", NULL, NULL, NULL, NULL));

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/* An answer that is no subscription: an error status, or a 201 Created without the Location or the subscription. */
static bool test_subscribe_response_failures(unit_test_ctx *ctx)
{
    static const struct { int status; const char *body; const char *location; int result; } cases[] = {
        { 404, "{\"status\":404,\"cause\":\"UNKNOWN_MBS_SESSION\"}", NULL, OGS_ERROR },
        { 201, "{\"subscription\":{\"nfcInstanceId\":\"7c3c2a4c-0000-4000-8000-000000000001\",\"mbsSessionId\":" UT_TMGI_SESSION_ID
               ",\"eventList\":[{\"eventType\":\"QOS_INFO\"}],\"notifyUri\":\"http://192.0.2.10:9000/notify/1\"}}", NULL, OGS_ERROR },
        { 201, "{}", UT_LOCATION, OGS_ERROR },
        { 201, "not json", UT_LOCATION, OGS_ERROR },
    };
    size_t i;

    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) {
        mb_smf_sc_mbs_context_t *context = __new_context(NULL);
        _priv_mbs_context_t *priv = _priv_mbs_context_from_public(context);

        UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENTS_SMF, 0, 0, 0, "http://192.0.2.10:9000/notify/1",
                                                     NULL, NULL, __subscription_cb, NULL));
        ogs_sbi_response_t *response = __response(cases[i].status, cases[i].body, cases[i].location);
        _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), response);
        ogs_sbi_response_free(response);

        UT_INT_EQUAL(__seen.calls, 1);
        UT_INT_EQUAL(__seen.result, cases[i].result);
        UT_BOOL_FALSE(__seen.has_rsp_data);
        UT_PTR_NULL(priv->subscription_id);
        if (i == 0) UT_STR_EQUAL(__seen.cause, "UNKNOWN_MBS_SESSION");
        /* so there is nothing to modify or to delete, and the subscription can be tried again */
        UT_BOOL_FALSE(mb_smf_sc_mbs_context_unsubscribe(context, NULL, NULL));
        UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENTS_SMF, 0, 0, 0, "http://192.0.2.10:9000/notify/1",
                                                     NULL, NULL, NULL, NULL));

        mb_smf_sc_mbs_context_free(context);
    }
    __reset();
    return true;
}

/*
 * A subscription is modified with a PATCH on the individual subscription resource: the events, the notification URI and
 * the expiry time that extends its life.
 * Case 474631ee23aa: the modification is the PATCH method on the URI of the individual subscription resource.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.3: “The NF Service Consumer shall modify the subscription by using HTTP method PATCH with the URI of the individual subscription resource to be modified as shown in Figure 5.3.2.9.3-1.”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.3: “1. The NF Service Consumer shall send a PATCH request (PatchData) targeting the URI of the individual subscription resource to be modified.”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.9.3: “2a. On success, the MB-SMF shall return a "200 OK" response, with the content (ContextStatusSubscription) containing a representation of the modified subscription.”
 */
static bool test_subscription_modify(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);
    _priv_mbs_context_t *priv = _priv_mbs_context_from_public(context);

    /* no subscription yet: nothing to modify */
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_subscription_modify(context, 0, 0, 1796126400, NULL, __subscription_cb, NULL));
    UT_BOOL_TRUE(__subscribed(context, MBS_CONTEXT_EVENTS_SMF, 0, 0));

    /* nothing to change */
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_subscription_modify(context, 0, 0, 0, NULL, __subscription_cb, NULL));

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscription_modify(context, MBS_CONTEXT_EVENT_QOS_INFO | MBS_CONTEXT_EVENT_SESSION_RELEASE,
                                                           MBS_CONTEXT_EVENT_SESSION_RELEASE, 1796126400,
                                                           "http://192.0.2.10:9000/notify/2", __subscription_cb, &__token));
    UT_INT_EQUAL(ut_sent_count(), 1);
    const ogs_sbi_request_t *request = ut_sent_request(0);
    UT_STR_EQUAL(request->h.method, OGS_SBI_HTTP_METHOD_PATCH);
    UT_STR_EQUAL(request->h.resource.component[0], "mbs-sessions");
    UT_STR_EQUAL(request->h.resource.component[1], "contexts");
    UT_STR_EQUAL(request->h.resource.component[2], "subscriptions");
    UT_STR_EQUAL(request->h.resource.component[3], "sub-77");
    UT_STR_NULL(request->h.resource.component[4]);

    cJSON *items = __sent_json(0);
    UT_PTR_NOT_NULL(items);
    UT_BOOL_TRUE(cJSON_IsArray(items));
    UT_INT_EQUAL(cJSON_GetArraySize(items), 3);
    int found = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, items) {
        UT_STR_EQUAL(__string_of(item, "op"), "replace");
        const char *path = __string_of(item, "path");
        cJSON *value = cJSON_GetObjectItemCaseSensitive(item, "value");
        UT_STR_NOT_NULL(path);
        UT_PTR_NOT_NULL(value);
        if (!strcmp(path, "/notifyUri")) {
            UT_BOOL_TRUE(cJSON_IsString(value));
            UT_STR_EQUAL(value->valuestring, "http://192.0.2.10:9000/notify/2");
            found |= 1;
        } else if (!strcmp(path, "/expiryTime")) {
            UT_BOOL_TRUE(cJSON_IsString(value));
            UT_BOOL_TRUE(!strncmp(value->valuestring, "2026-12-01T12:00:00", 19));
            found |= 2;
        } else if (!strcmp(path, "/eventList")) {
            UT_BOOL_TRUE(cJSON_IsArray(value));
            UT_INT_EQUAL(cJSON_GetArraySize(value), 2);
            UT_STR_EQUAL(__string_of(cJSON_GetArrayItem(value, 0), "eventType"), "QOS_INFO");
            UT_STR_EQUAL(__string_of(cJSON_GetArrayItem(value, 0), "reportingMode"), "CONTINUOUS");
            UT_STR_EQUAL(__string_of(cJSON_GetArrayItem(value, 1), "eventType"), "SESSION_RELEASE");
            UT_STR_EQUAL(__string_of(cJSON_GetArrayItem(value, 1), "reportingMode"), "ONE_TIME");
            found |= 4;
        }
    }
    UT_INT_EQUAL(found, 7);
    cJSON_Delete(items);

    /* the 200 OK with the subscription as it is now */
    ogs_sbi_response_t *response = __response(200,
            "{\"nfcInstanceId\":\"7c3c2a4c-0000-4000-8000-000000000001\",\"mbsSessionId\":" UT_TMGI_SESSION_ID ","
            "\"eventList\":[{\"eventType\":\"QOS_INFO\"}],\"notifyUri\":\"http://192.0.2.10:9000/notify/2\","
            "\"expiryTime\":\"2026-12-01T12:00:00Z\"}", NULL);
    _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), response);
    ogs_sbi_response_free(response);
    UT_INT_EQUAL(__seen.calls, 1);
    UT_INT_EQUAL(__seen.result, OGS_DONE);
    UT_BOOL_FALSE(__seen.has_rsp_data);
    UT_INT_EQUAL((long)priv->expiry_time, 1796126400);
    UT_STR_EQUAL(priv->subscription_id, "sub-77");

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/*
 * The subscription is deleted with a DELETE on the subscription resource, and "204 No Content" ends it.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.10.1: “1. The NF Service Consumer shall send a DELETE request (subscriptionId) targeting the subscription resource to be deleted.”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.10.1: “2a. On success, the MB-SMF shall return a "204 No Content" response.”
 */
static bool test_unsubscribe(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);
    _priv_mbs_context_t *priv = _priv_mbs_context_from_public(context);

    /* nothing to delete before the subscription exists */
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_unsubscribe(context, __unsubscribe_cb, NULL));
    UT_BOOL_TRUE(__subscribed(context, MBS_CONTEXT_EVENTS_SMF, 0, 0));

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_unsubscribe(context, __unsubscribe_cb, &__token));
    UT_INT_EQUAL(ut_sent_count(), 1);
    const ogs_sbi_request_t *request = ut_sent_request(0);
    UT_STR_EQUAL(request->h.method, OGS_SBI_HTTP_METHOD_DELETE);
    UT_STR_EQUAL(request->h.resource.component[0], "mbs-sessions");
    UT_STR_EQUAL(request->h.resource.component[1], "contexts");
    UT_STR_EQUAL(request->h.resource.component[2], "subscriptions");
    UT_STR_EQUAL(request->h.resource.component[3], "sub-77");
    UT_STR_NULL(request->h.resource.component[4]);
    UT_PTR_NULL(request->http.content);

    /* one deletion at a time */
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_unsubscribe(context, __unsubscribe_cb, NULL));

    ogs_sbi_response_t *response = __response(204, NULL, NULL);
    _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), response);
    ogs_sbi_response_free(response);
    UT_INT_EQUAL(__seen.calls, 1);
    UT_INT_EQUAL(__seen.result, OGS_DONE);
    UT_BOOL_TRUE(__seen.data == &__token);
    UT_PTR_NULL(priv->subscription_id);

    /* it is gone: there is nothing more to delete, and a new one can be made */
    UT_BOOL_FALSE(mb_smf_sc_mbs_context_unsubscribe(context, __unsubscribe_cb, NULL));
    UT_BOOL_TRUE(mb_smf_sc_mbs_context_subscribe(context, MBS_CONTEXT_EVENTS_SMF, 0, 0, 0, "http://192.0.2.10:9000/n", NULL, NULL, NULL, NULL));

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/* A refusal of the deletion leaves the subscription as it was, and a timeout is reported as one. */
static bool test_unsubscribe_failures(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);
    _priv_mbs_context_t *priv = _priv_mbs_context_from_public(context);

    UT_BOOL_TRUE(__subscribed(context, MBS_CONTEXT_EVENTS_SMF, 0, 0));

    UT_BOOL_TRUE(mb_smf_sc_mbs_context_unsubscribe(context, __unsubscribe_cb, NULL));
    ogs_sbi_response_t *response = __response(404, "{\"status\":404,\"cause\":\"SUBSCRIPTION_NOT_FOUND\"}", NULL);
    _nmbsmf_mbs_context_answer(priv, ut_sent_request(0), response);
    ogs_sbi_response_free(response);
    UT_INT_EQUAL(__seen.calls, 1);
    UT_INT_EQUAL(__seen.result, OGS_ERROR);
    UT_STR_EQUAL(__seen.cause, "SUBSCRIPTION_NOT_FOUND");
    UT_STR_EQUAL(priv->subscription_id, "sub-77");

    __reset();
    UT_BOOL_TRUE(mb_smf_sc_mbs_context_unsubscribe(context, __unsubscribe_cb, NULL));
    _nmbsmf_mbs_context_request_timed_out(priv, ut_sent_request(0));
    UT_INT_EQUAL(__seen.calls, 1);
    UT_INT_EQUAL(__seen.result, OGS_ETIMEDOUT);
    UT_STR_EQUAL(priv->subscription_id, "sub-77");

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/*
 * A ContextStatusNotify of the MB-SMF is found by its notification correlation ID, each event it reports goes to the
 * callback of the subscription, and the answer is "204 No Content".
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.11.1: “- Notification Correlation ID, if available in the subscription;”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.11.1: “2a. On success, a "204 No Content" response shall be returned.”
 */
static ogs_sbi_request_t *__notify_request(const char *body)
{
    ogs_sbi_request_t *request = ogs_sbi_request_new();
    request->http.content = ogs_strdup(body);
    request->http.content_length = strlen(body);
    return request;
}

static bool test_notify(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);
    _priv_mbs_context_t *priv = _priv_mbs_context_from_public(context);
    UT_BOOL_TRUE(__subscribed(context, MBS_CONTEXT_EVENTS_SMF, 0, 0));

    char *body = ogs_msprintf("{\"notifyCorrelationId\":\"%s\",\"reportList\":["
            "{\"eventType\":\"STATUS_INFO\",\"timeStamp\":\"2026-12-01T10:00:00Z\",\"statusInfo\":\"INACTIVE\"},"
            "{\"eventType\":\"SESSION_RELEASE\",\"timeStamp\":\"2026-12-01T10:00:01Z\"}]}", priv->correlation_id);
    ogs_sbi_request_t *request = __notify_request(body);
    ogs_free(body);

    ogs_sbi_response_t *response = mb_smf_sc_mbs_context_notify(request);
    UT_PTR_NOT_NULL(response);
    UT_INT_EQUAL(response->status, OGS_SBI_HTTP_STATUS_NO_CONTENT);
    UT_INT_EQUAL(__notified, 2);
    UT_INT_EQUAL(__notified_types[0], OpenAPI_context_status_event_type_STATUS_INFO);
    UT_INT_EQUAL(__notified_types[1], OpenAPI_context_status_event_type_SESSION_RELEASE);
    ogs_sbi_response_free(response);
    ogs_sbi_request_free(request);

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

/*
 * A notification that is not understood, or is for a subscription that this consumer does not have, is refused.
 * Basis: TS 29.500 V19.7.1 clause 5.2.7.2: “The notification request is rejected because the callback URI still exists in the receiver of the notification, but the specific resource context identified within the notification content is not found in the NF service consumer.”
 */
static bool test_notify_refused(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_context_t *context = __new_context(NULL);
    UT_BOOL_TRUE(__subscribed(context, MBS_CONTEXT_EVENTS_SMF, 0, 0));

    static const char *const bodies[] = {
        "{\"notifyCorrelationId\":\"no-such-subscription\",\"reportList\":[{\"eventType\":\"SESSION_RELEASE\",\"timeStamp\":\"2026-12-01T10:00:01Z\"}]}",
        "{\"reportList\":[{\"eventType\":\"SESSION_RELEASE\",\"timeStamp\":\"2026-12-01T10:00:01Z\"}]}",
        "{\"reportList\":42}",
        "not json",
    };
    size_t i;

    for (i = 0; i < sizeof(bodies)/sizeof(bodies[0]); i++) {
        ogs_sbi_request_t *request = __notify_request(bodies[i]);
        ogs_sbi_response_t *response = mb_smf_sc_mbs_context_notify(request);
        UT_PTR_NOT_NULL(response);
        UT_INT_EQUAL(response->status, OGS_SBI_HTTP_STATUS_BAD_REQUEST);
        ogs_sbi_response_free(response);
        ogs_sbi_request_free(request);
    }
    UT_INT_EQUAL(__notified, 0);

    /* and a request with no content at all */
    ogs_sbi_request_t *empty = ogs_sbi_request_new();
    ogs_sbi_response_t *response = mb_smf_sc_mbs_context_notify(empty);
    UT_PTR_NOT_NULL(response);
    UT_INT_EQUAL(response->status, OGS_SBI_HTTP_STATUS_BAD_REQUEST);
    ogs_sbi_response_free(response);
    ogs_sbi_request_free(empty);

    mb_smf_sc_mbs_context_free(context);
    __reset();
    return true;
}

#define DESC(test, text) static const unit_test_t test##_desc = { .name = "nmbsmf-mbs-context: " text, .fn = test }

DESC(test_update_request, "a ContextUpdate to start MBS data reception is a POST with the consumer, the session and the action");
DESC(test_update_request_terminate_area, "a ContextUpdate to terminate names the Area Session ID of a location dependent session");
DESC(test_update_request_dl_tunnel, "the DL F-TEID of the UPF is sent as the base64 of the F-TEID with the interface type N19mb");
DESC(test_update_response, "the answers to a ContextUpdate: 200 with the multicast transport address, 204, an error, no answer");
DESC(test_subscribe_request, "a ContextStatusSubscribe names the consumer, session, events, notification URI and correlation ID");
DESC(test_subscribe_request_event_options, "a ContextStatusSubscribe carries the reporting mode, immediate report and expiry time [56b189552a1f]");
DESC(test_subscribe_response, "the 201 of a ContextStatusSubscribe gives the subscription its id, and its reports are told as events");
DESC(test_subscribe_response_failures, "an answer to a ContextStatusSubscribe that is no subscription leaves no subscription");
DESC(test_subscription_modify, "a subscription is modified by a PATCH on its resource [474631ee23aa]");
DESC(test_unsubscribe, "a ContextStatusUnSubscribe is a DELETE on the subscription resource, 204 ends the subscription");
DESC(test_unsubscribe_failures, "a refused or unanswered ContextStatusUnSubscribe leaves the subscription");
DESC(test_notify, "a ContextStatusNotify is found by its correlation ID, its events are told, and it is answered with 204");
DESC(test_notify_refused, "a ContextStatusNotify that is not understood or not for a subscription of ours is refused");

__attribute__ ((constructor))
static void _init_context_nmbsmf_tests()
{
    register_unit_test(&test_update_request_desc);
    register_unit_test(&test_update_request_terminate_area_desc);
    register_unit_test(&test_update_request_dl_tunnel_desc);
    register_unit_test(&test_update_response_desc);
    register_unit_test(&test_subscribe_request_desc);
    register_unit_test(&test_subscribe_request_event_options_desc);
    register_unit_test(&test_subscribe_response_desc);
    register_unit_test(&test_subscribe_response_failures_desc);
    register_unit_test(&test_subscription_modify_desc);
    register_unit_test(&test_unsubscribe_desc);
    register_unit_test(&test_unsubscribe_failures_desc);
    register_unit_test(&test_notify_desc);
    register_unit_test(&test_notify_refused_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
