/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The MBS Session ID and the status subscriptions of the Nmbsmf_MBSSession consumer, run on the library sources as they
 * are: what the library puts in the MBS Session ID and in the subscription request it sends, and what it makes of a
 * notification of the MB-SMF.
 * Basis: 3GPP TS 29.532 V19.3.0, clauses 5.3.2.2.1, 5.3.2.6.2 and 5.3.2.8.1; 3GPP TS 29.571 V19.8.0, clauses 5.9.4.1,
 * 5.9.4.7 and 5.9.4.10.
 * Baseline: TS 29.532 V19.3.0, TS 29.571 V19.8.0
 */
#include <stdbool.h>
#include <string.h>
#include <time.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/create_rsp_data.h"
#include "openapi/model/mbs_session_event_report.h"
#include "openapi/model/mbs_session_event_report_list.h"

#include "context.h"
#include "priv_mbs-session.h"
#include "priv_mbs-status-subscription.h"
#include "priv_tmgi.h"
#include "ssm-addr.h"
#include "nmbsmf-mbs-session-build.h"
#include "nmbsmf-mbs-session-handle.h"

#include "real-session-seams.h"
#include "unit-test.h"

#define UT_SSM_ID \
    "\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}"
#define UT_LOCATION "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/3f1c"

/* A multicast MBS session of a consumer, identified by an SSM and by a TMGI. */
static _priv_mbs_session_t *__new_session(bool location_dependent)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    _priv_tmgi_t *tmgi = _tmgi_create(NULL, NULL);
    struct in_addr source, dest;

    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = false;
    session->session.location_dependent = location_dependent;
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

static ogs_sbi_message_t *__create_response(const char *json_text)
{
    ogs_sbi_message_t *message = ogs_calloc(1, sizeof(*message));
    message->res_status = OGS_SBI_HTTP_STATUS_CREATED;
    message->http.location = ogs_strdup(UT_LOCATION);
    cJSON *json = cJSON_Parse(json_text);
    if (json) {
        message->CreateRspData = OpenAPI_create_rsp_data_parseFromJSON(json);
        cJSON_Delete(json);
    }
    return message;
}

static void __free_response(ogs_sbi_message_t *message)
{
    if (!message) return;
    if (message->CreateRspData) OpenAPI_create_rsp_data_free(message->CreateRspData);
    if (message->http.location) ogs_free(message->http.location);
    ogs_free(message);
}

/* The body of a request that the library built, as JSON (the caller deletes it). */
static cJSON *__request_json(ogs_sbi_request_t *req)
{
    cJSON *json;

    if (!req) return NULL;
    json = cJSON_Parse(req->http.content);
    ogs_sbi_request_free(req);
    return json;
}

static const cJSON *__path(const cJSON *json, const char *a, const char *b, const char *c)
{
    const cJSON *item = json;

    if (a && item) item = cJSON_GetObjectItemCaseSensitive(item, a);
    if (b && item) item = cJSON_GetObjectItemCaseSensitive(item, b);
    if (c && item) item = cJSON_GetObjectItemCaseSensitive(item, c);
    return item;
}

/*
 * Case c9f5ab4b3c91: the NID of an SNPN goes to the MB-SMF in the MBS Session ID, with the TMGI or the SSM, in the
 * Create request and in the subscription request, and a session without one sends none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.1: “Network Identity used together with the TMGI to identify an MBS session in an SNPN”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “MBS session identifier (TMGI and/or SSM, and NID for an SNPN)”
 */
static bool test_c9f5ab4b3c91_nid_is_sent_in_the_mbs_session_id(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(false);
    _priv_mbs_status_subscription_t subsc;
    cJSON *json;
    const cJSON *nid;

    /* a PLMN: no NID */
    json = __request_json(_nmbsmf_mbs_session_build_create((void*)session, NULL));
    UT_PTR_NOT_NULL(__path(json, "mbsSession", "mbsSessionId", NULL));
    UT_PTR_NULL(__path(json, "mbsSession", "mbsSessionId", "nid"));
    cJSON_Delete(json);

    /* an SNPN: the NID, 11 hexadecimal digits */
    session->session.nid = ogs_calloc(1, sizeof(*session->session.nid));
    *session->session.nid = 0x123456789AB;
    json = __request_json(_nmbsmf_mbs_session_build_create((void*)session, NULL));
    nid = __path(json, "mbsSession", "mbsSessionId", "nid");
    UT_PTR_NOT_NULL(nid);
    UT_BOOL_TRUE(cJSON_IsString(nid));
    UT_STR_EQUAL(nid->valuestring, "123456789AB");
    UT_PTR_NOT_NULL(__path(json, "mbsSession", "mbsSessionId", "tmgi"));
    cJSON_Delete(json);

    /* the subscription request names the session the same way */
    memset(&subsc, 0, sizeof(subsc));
    subsc.flags = MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS;
    subsc.session = session;
    json = __request_json(_nmbsmf_mbs_session_build_status_subscription_create((void*)session, &subsc));
    nid = __path(json, "subscription", "mbsSessionId", "nid");
    UT_PTR_NOT_NULL(nid);
    UT_BOOL_TRUE(cJSON_IsString(nid));
    UT_STR_EQUAL(nid->valuestring, "123456789AB");
    cJSON_Delete(json);

    __delete_session(session);
    return true;
}

/*
 * Case c9f5ab4b3c91: the NID that the MB-SMF gives in the MBS Session ID of its Create response is kept with the
 * session, in the version of it that the library holds as accepted too; an answer without one leaves none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.1: “Network Identity used together with the TMGI to identify an MBS session in an SNPN”
 */
static bool test_c9f5ab4b3c91_nid_is_read_from_the_create_response(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    ogs_sbi_message_t *message;

    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = false;
    message = __create_response(
            "{\"mbsSession\":{\"mbsSessionId\":{" UT_SSM_ID ",\"nid\":\"0123456789aB\"},\"serviceType\":\"MULTICAST\"}}");
    UT_PTR_NOT_NULL(message->CreateRspData);
    /* not 11 digits: not a NID, the session keeps none */
    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);
    UT_PTR_NULL(session->session.nid);
    __free_response(message);

    message = __create_response(
            "{\"mbsSession\":{\"mbsSessionId\":{" UT_SSM_ID ",\"nid\":\"123456789aB\"},\"serviceType\":\"MULTICAST\"}}");
    UT_PTR_NOT_NULL(message->CreateRspData);
    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);
    UT_PTR_NOT_NULL(session->session.nid);
    UT_BOOL_TRUE(*session->session.nid == 0x123456789ABULL);
    UT_PTR_NOT_NULL(session->previous_session);
    UT_PTR_NOT_NULL(session->previous_session->nid);
    UT_BOOL_TRUE(session->previous_session->nid != session->session.nid);
    UT_BOOL_TRUE(*session->previous_session->nid == 0x123456789ABULL);
    UT_BOOL_TRUE(_mbs_session_public_equal(&session->session, session->previous_session));
    __free_response(message);

    /* the answer of a PLMN has none: what the session holds is not taken away */
    message = __create_response(
            "{\"mbsSession\":{\"mbsSessionId\":{" UT_SSM_ID "},\"serviceType\":\"MULTICAST\"}}");
    UT_PTR_NOT_NULL(message->CreateRspData);
    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);
    UT_PTR_NOT_NULL(session->session.nid);
    __free_response(message);

    _mbs_session_delete(session);
    return true;
}

/*
 * Case 6355f1eb16da: the subscription request for a location dependent MBS session carries its Area Session ID, the
 * one the MB-SMF gave when it created the session, also when that is 0; a session that is not location dependent gives
 * none.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.7: “It shall be present for a location dependent MBS session, except for an MBS session subscription request that is sent within an MBS session creation request”
 */
static bool test_6355f1eb16da_subscription_carries_the_area_session_id(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(true);
    _priv_mbs_status_subscription_t subsc;
    cJSON *json;
    const cJSON *area;

    memset(&subsc, 0, sizeof(subsc));
    subsc.flags = MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS;
    subsc.session = session;

    /* the Area Session ID of the session, which the subscription does not repeat */
    session->session.area_session_id = ogs_calloc(1, sizeof(*session->session.area_session_id));
    *session->session.area_session_id = 9;
    json = __request_json(_nmbsmf_mbs_session_build_status_subscription_create((void*)session, &subsc));
    area = __path(json, "subscription", "areaSessionId", NULL);
    UT_PTR_NOT_NULL(area);
    UT_BOOL_TRUE(cJSON_IsNumber(area));
    UT_INT_EQUAL((int)area->valuedouble, 9);
    cJSON_Delete(json);

    /* 0 is an Area Session ID as well */
    *session->session.area_session_id = 0;
    json = __request_json(_nmbsmf_mbs_session_build_status_subscription_create((void*)session, &subsc));
    area = __path(json, "subscription", "areaSessionId", NULL);
    UT_PTR_NOT_NULL(area);
    UT_INT_EQUAL((int)area->valuedouble, 0);
    cJSON_Delete(json);

    /* the one of the subscription, when it has one, is the one sent */
    subsc.area_session_id = 4;
    json = __request_json(_nmbsmf_mbs_session_build_status_subscription_create((void*)session, &subsc));
    area = __path(json, "subscription", "areaSessionId", NULL);
    UT_PTR_NOT_NULL(area);
    UT_INT_EQUAL((int)area->valuedouble, 4);
    cJSON_Delete(json);

    /* a session that is not location dependent: none */
    subsc.area_session_id = 0;
    session->session.location_dependent = false;
    json = __request_json(_nmbsmf_mbs_session_build_status_subscription_create((void*)session, &subsc));
    UT_PTR_NOT_NULL(__path(json, "subscription", "mbsSessionId", NULL));
    UT_PTR_NULL(__path(json, "subscription", "areaSessionId", NULL));
    cJSON_Delete(json);

    __delete_session(session);
    return true;
}

/* What the callback of the tests was told */
static struct {
    int calls;
    int event_type;
    time_t event_time;
} __notified;

static void __notification_cb(const mb_smf_sc_mbs_status_notification_result_t *result, void *data)
{
    (void)data;
    __notified.calls++;
    __notified.event_type = result->event_type;
    __notified.event_time = result->event_time;
}

/*
 * Case 2c48affac224: a report of the MB-SMF without timeStamp is valid, and the application gets the notification with
 * the time it arrived; a time stamp that is not a time still makes the report to be skipped.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.10: “This IE should be present, if available.”
 */
static bool test_2c48affac224_report_without_time_stamp(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session(false);
    _priv_mbs_status_subscription_t subsc;
    OpenAPI_list_t *reports;
    time_t before, after;

    memset(&subsc, 0, sizeof(subsc));
    subsc.flags = MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY;
    subsc.session = session;
    subsc.callback = __notification_cb;

    /* a time stamp that is not a time: skipped, as before */
    memset(&__notified, 0, sizeof(__notified));
    reports = OpenAPI_list_create();
    OpenAPI_list_add(reports, OpenAPI_mbs_session_event_report_create(OpenAPI_mbs_session_event_type_MBS_REL_TMGI_EXPIRY,
            ogs_strdup("not a time"), NULL, OpenAPI_broadcast_delivery_status_NULL));
    UT_INT_EQUAL(_nmbsmf_mbs_session_subscription_report_list_handler(&subsc, reports), 1);
    UT_INT_EQUAL(__notified.calls, 0);
    {
        OpenAPI_lnode_t *node;
        OpenAPI_list_for_each(reports, node) OpenAPI_mbs_session_event_report_free(node->data);
        OpenAPI_list_free(reports);
    }

    /* no time stamp: reported, with the time of arrival */
    memset(&__notified, 0, sizeof(__notified));
    reports = OpenAPI_list_create();
    OpenAPI_list_add(reports, OpenAPI_mbs_session_event_report_create(OpenAPI_mbs_session_event_type_MBS_REL_TMGI_EXPIRY,
            NULL, NULL, OpenAPI_broadcast_delivery_status_NULL));
    before = time(NULL);
    UT_INT_EQUAL(_nmbsmf_mbs_session_subscription_report_list_handler(&subsc, reports), 1);
    after = time(NULL);
    UT_INT_EQUAL(__notified.calls, 1);
    UT_INT_EQUAL(__notified.event_type, MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY);
    UT_BOOL_TRUE(__notified.event_time >= before && __notified.event_time <= after);
    {
        OpenAPI_lnode_t *node;
        OpenAPI_list_for_each(reports, node) OpenAPI_mbs_session_event_report_free(node->data);
        OpenAPI_list_free(reports);
    }

    __delete_session(session);
    return true;
}

static const unit_test_t test_c9f5ab4b3c91_nid_is_sent_in_the_mbs_session_id_desc = {
    .name = "status-subscription: the NID of the session is sent in the MBS Session ID of the Create and of the subscription",
    .fn = test_c9f5ab4b3c91_nid_is_sent_in_the_mbs_session_id
};

static const unit_test_t test_c9f5ab4b3c91_nid_is_read_from_the_create_response_desc = {
    .name = "status-subscription: the NID of the MBS Session ID of the Create response is kept with the session",
    .fn = test_c9f5ab4b3c91_nid_is_read_from_the_create_response
};

static const unit_test_t test_6355f1eb16da_subscription_carries_the_area_session_id_desc = {
    .name = "status-subscription: the subscription to a location dependent session carries its Area Session ID",
    .fn = test_6355f1eb16da_subscription_carries_the_area_session_id
};

static const unit_test_t test_2c48affac224_report_without_time_stamp_desc = {
    .name = "status-subscription: a report of the MB-SMF without timeStamp is notified with the time of arrival",
    .fn = test_2c48affac224_report_without_time_stamp
};

__attribute__ ((constructor))
static void _init_session_status_subscription_tests()
{
    register_unit_test(&test_c9f5ab4b3c91_nid_is_sent_in_the_mbs_session_id_desc);
    register_unit_test(&test_c9f5ab4b3c91_nid_is_read_from_the_create_response_desc);
    register_unit_test(&test_6355f1eb16da_subscription_carries_the_area_session_id_desc);
    /* last: against a library that hands the missing time stamp to strptime() it is a crash */
    register_unit_test(&test_2c48affac224_report_without_time_stamp_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
