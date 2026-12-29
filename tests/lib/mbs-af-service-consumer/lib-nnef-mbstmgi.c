/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF as the consumer of Nnef_MBSTMGI of the NEF: the allocation and the refresh of TMGIs, their deallocation, and
 * the notification of the expiry of their timer.
 * Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.29.2 and 5.19.
 * Baseline: TS 29.522 V19.7.0
 */
#include <string.h>

#include "af-test-util.h"
#include "unit-test.h"

#define TMGI "{\"mbsServiceId\":\"000001\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}"
#define TAI_AREA "{\"taiList\":[{\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"},\"tac\":\"000001\"}]}"
#define CIVIC_AREA "{\"civicAddressList\":[{\"country\":\"CH\"}]}"
#define MIN_ALLOC "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":2}}"

static ogs_sbi_request_t *build(mbs_af_sc_op_id_t op, const char *body_json, char *emsg)
{
    cJSON *body = body_json ? cJSON_Parse(body_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build(op, AF_API_ROOT, body, emsg, MBS_AF_SC_ERR_LEN);

    if (body) cJSON_Delete(body);
    return req;
}

/*
 * Cases 6159a8bfe39b, 746ffbe8e8a0, 6236c349d4c9, 9743686b373d and 13949ed3f334: the allocation of TMGIs is a POST of a TmgiAllocRequest
 * TS 23.247 V19.3.0 clause 9.4.2.2: “Inputs, Required: Number of TMGIs (may be zero if only a refresh of expiry time is requested).”
 * TS 29.522 V19.7.0 clause 4.4.29.2.1: "The procedures described in the clauses below are used by an AF to request and manage TMGI(s) for MBS session(s) as defined in clause 7.1 of 3GPP TS 23.247 [53]."
 * TS 29.522 V19.7.0 clause 4.4.29.2.2: "This procedure is used by an AF to request the allocation of TMGI(s) for new MBS session(s) or the refresh of the expiry time of already allocated MBS TMGI(s)."
 * TS 29.522 V19.7.0 clause 4.4.29.2.2: "an AF shall send a Nnef_MBSTMGI_Allocation request message to the NEF using the HTTP POST method with the request body including the TmgiAllocRequest data structure"
 * TS 29.522 V19.7.0 clause 5.19.3.2.1: "The custom operation enables an AF to request the allocation of TMGI(s) for new MBS session(s) or the refresh of the expiry time of already allocated TMGI(s)."
 */
static bool test_allocation_is_a_post_of_the_tmgi_alloc_request(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, MIN_ALLOC, emsg);

    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, "POST");
    UT_STR_EQUAL(req->h.uri, AF_API_ROOT "/3gpp-mbs-tmgi/v1/allocate");
    UT_STR_EQUAL(af_test_header(req->http.headers, "Content-Type"), "application/json");
    AF_CONTAINS(req->http.content, "\"tmgiParams\"");
    AF_CONTAINS(req->http.content, "\"tmgiNumber\":2");
    ogs_sbi_request_free(req);

    /* the refresh of the expiry time names the TMGIs that are refreshed */
    req = build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiList\":[" TMGI "]}}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"tmgiList\"");
    ogs_sbi_request_free(req);
    return true;
}

/*
 * Case c8183a06eea9: the AF identifier is mandatory
 * TS 29.522 V19.7.0 Table 5.19.5.2.2-1: "afId | string | M | 1 | Contains the identifier of the AF that is sending the request."
 *
 * Case 5d0e71ea5a82: so are the parameters of the allocation
 * TS 29.522 V19.7.0 Table 5.19.5.2.2-1: "tmgiParams | TmgiAllocate | M | 1 | Contains the parameters to request the allocation of TMGI(s) for new MBS session(s) or the refresh of the expiry time of already allocated MBS TMGI(s)."
 */
static bool test_allocation_needs_the_af_id_and_the_tmgi_parameters(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, "{\"tmgiParams\":{\"tmgiNumber\":2}}", emsg));
    AF_CONTAINS(emsg, "afId");
    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, "{\"afId\":\"af1\"}", emsg));
    AF_CONTAINS(emsg, "tmgiParams");
    /* the number of TMGIs is at least 1 (TS 29.532 TmgiAllocate) */
    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":0}}", emsg));
    AF_CONTAINS(emsg, "tmgiNumber");
    return true;
}

/*
 * Cases c605c397efcf and 874fab72c9e7: the notification URI is optional
 * TS 29.522 V19.7.0 clause 4.4.29.2.2: “- within the "notificationUri" attribute, the notification URI via which the AF desires to receive notifications on timer expiry for TMGI(s);”
 * TS 29.522 V19.7.0 Table 5.19.5.2.2-1: "notificationUri | Uri | O | 0..1 | The notification URI via which the AF desires to receive notifications on timer expiry for MBS TMGI(s)."
 */
static bool test_allocation_carries_the_notification_uri_when_given(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
        "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"notificationUri\":\"https://af.example.com/tmgi-expiry\"}",
        emsg);

    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"notificationUri\":\"https://af.example.com/tmgi-expiry\"");
    ogs_sbi_request_free(req);

    req = build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, MIN_ALLOC, emsg);
    UT_PTR_NOT_NULL(req);
    UT_BOOL_FALSE(strstr(req->http.content, "notificationUri") != NULL);
    ogs_sbi_request_free(req);

    /* a notification URI is a string */
    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
                      "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"notificationUri\":5}", emsg));
    AF_CONTAINS(emsg, "notificationUri");
    return true;
}

/*
 * Cases 47b3867639e7, b02a89163881 and bcc5496ea040: the MBS service area is given as a TAI and cell list or as an
 * external area, and not as both
 * TS 29.522 V19.7.0 Table 5.19.5.2.2-1: "mbsServiceArea | MbsServiceArea | O | 0..1 | Indicates the MBS service area for the TMGI(s) to be allocated. This attribute may be provided by the AF for a local MBS service. (NOTE)"
 * TS 29.522 V19.7.0 Table 5.19.5.2.2-1: "extMbsServiceArea | ExternalMbsServiceArea | O | 0..1 | Indicates the external MBS service area for the TMGI(s) to be allocated. This attribute may be provided by the AF for a local MBS service. (NOTE)"
 * TS 29.522 V19.7.0 Table 5.19.5.2.2-1: "NOTE: These attributes are mutually exclusive. Either one of them may be present."
 */
static bool test_allocation_takes_one_of_the_two_forms_of_service_area(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
        "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"mbsServiceArea\":" TAI_AREA "}", emsg);

    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"mbsServiceArea\"");
    ogs_sbi_request_free(req);

    req = build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
        "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"extMbsServiceArea\":" CIVIC_AREA "}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"extMbsServiceArea\"");
    ogs_sbi_request_free(req);

    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
        "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"mbsServiceArea\":" TAI_AREA
        ",\"extMbsServiceArea\":" CIVIC_AREA "}", emsg));
    AF_CONTAINS(emsg, "mutually exclusive");

    /* an area without TAIs and without cells is not an MBS service area */
    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
        "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"mbsServiceArea\":{}}", emsg));
    AF_CONTAINS(emsg, "mbsServiceArea");
    return true;
}

/*
 * Case 8ac3e0951651: a test notification is requested only with the feature that defines it
 * TS 29.522 V19.7.0 clause 4.4.29.2.2: “- within the "requestTestNotification" attribute, an indication on whether the NEF should send a test notification, if the "Notification_test_event" feature is supported;”
 * TS 29.522 V19.7.0 Table 5.19.5.2.2-1: "requestTestNotification | boolean | O | 0..1 | Indicates whether sending a test notification shall be performed."
 */
static bool test_a_test_notification_is_requested_with_its_feature_only(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
        "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"requestTestNotification\":true}", emsg));
    AF_CONTAINS(emsg, "Notification_test_event");

    /* the feature is number 2 of the MBSTMGI API: the string 2 announces it */
    req = build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
        "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"requestTestNotification\":true,\"suppFeat\":\"2\"}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"requestTestNotification\":true");
    ogs_sbi_request_free(req);
    return true;
}

/*
 * Case 586a50e8619f: the Websocket configuration needs the Notification_websocket feature
 * TS 29.522 V19.7.0 clause 4.4.29.2.2: “- within the "websockNotifConfig" attribute, the configuration parameters to set up notification delivery over Websocket protocol, if the "Notification_websocket" feature is supported; and/or”
 * TS 29.522 V19.7.0 Table 5.19.6-1: "This feature requires that the Notification_test_event feature is also supported."
 */
static bool test_websocket_delivery_is_requested_with_its_feature_only(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;
#define WS_BODY "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1}," \
                "\"websockNotifConfig\":{\"requestWebsocketUri\":true}"

    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, WS_BODY ",\"suppFeat\":\"0\"}", emsg));
    AF_CONTAINS(emsg, "Notification_websocket");
    /* feature 1 without feature 2 */
    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, WS_BODY ",\"suppFeat\":\"1\"}", emsg));
    AF_CONTAINS(emsg, "Notification_test_event");
    req = build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, WS_BODY ",\"suppFeat\":\"3\"}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"websockNotifConfig\"");
    ogs_sbi_request_free(req);
    return true;
}

/*
 * Case 58cdb160802b: the supported features are given, when there is a negotiation
 * TS 29.522 V19.7.0 Table 5.19.5.2.2-1: "suppFeat | SupportedFeatures | C | 0..1 | Indicates the features supported by the AF."
 */
static bool test_allocation_carries_the_supported_features(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
        "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"suppFeat\":\"3\"}", emsg);

    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"suppFeat\":\"3\"");
    ogs_sbi_request_free(req);
    /* the value is a string of hexadecimal digits */
    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI,
        "{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"suppFeat\":\"xyz\"}", emsg));
    AF_CONTAINS(emsg, "suppFeat");
    return true;
}

/*
 * Case 41a03f845f32: the answer to an allocation holds the allocation information
 * TS 29.522 V19.7.0 Table 5.19.5.2.3-1: "tmgiInfo | TmgiAllocated | M | 1 | Contains the MBS TMGI(s) allocation information or the refreshed expiry time for already allocated MBS TMGI(s)."
 *
 * Case 197acd169d68: the features of the answer are those of both the AF and the NEF
 * TS 29.522 V19.7.0 Table 5.19.5.2.3-1: "suppFeat | SupportedFeatures | C | 0..1 | Indicates the features supported by both the AF and the NEF."
 */
static bool test_the_200_answer_holds_tmgi_info_and_the_common_features(unit_test_ctx *ctx)
{
    cJSON *request = cJSON_Parse("{\"afId\":\"af1\",\"tmgiParams\":{\"tmgiNumber\":1},\"suppFeat\":\"3\"}");
    ogs_sbi_response_t *rsp = af_test_response(200, "application/json", NULL,
        "{\"tmgiInfo\":{\"tmgiList\":[" TMGI "],\"expirationTime\":\"2026-12-22T10:00:00Z\"},\"suppFeat\":\"2\"}");
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, request, rsp);

    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    UT_PTR_NOT_NULL(cJSON_GetObjectItem(cJSON_GetObjectItem(res->body, "tmgiInfo"), "tmgiList"));
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    /* no tmgiInfo */
    rsp = af_test_response(200, "application/json", NULL, "{\"suppFeat\":\"2\"}");
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, request, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    AF_CONTAINS(res->error, "tmgiInfo");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    /* a feature that the AF did not announce */
    rsp = af_test_response(200, "application/json", NULL,
        "{\"tmgiInfo\":{\"tmgiList\":[" TMGI "],\"expirationTime\":\"2026-12-22T10:00:00Z\"},\"suppFeat\":\"7\"}");
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, request, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    AF_CONTAINS(res->error, "suppFeat");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    cJSON_Delete(request);
    return true;
}

/*
 * Cases d81cc47d1726, efa82beb4857 and 88a2a10f267c: the deallocation is a POST of a TmgiDeallocRequest and the
 * answer is 204
 * TS 29.522 V19.7.0 clause 4.4.29.2.3: "This procedure is used by an AF to request the deallocation of previously allocated MBS TMGI(s)."
 * TS 29.522 V19.7.0 clause 4.4.29.2.3: "an AF shall send a Nnef_MBSTMGI_Deallocation request message to the NEF using the HTTP POST method with the request body including the TmgiDeallocRequest data structure"
 * TS 29.522 V19.7.0 clause 5.19.3.3.1: "The custom operation enables an AF to request the deallocation of TMGI(s)."
 * TS 29.522 V19.7.0 Table 5.19.3.3.2-2: "n/a | | | 204 No Content | Successful case: The requested MBS TMGI(s) are deallocated."
 */
static bool test_deallocation_is_a_post_and_is_answered_with_204(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_TMGI_DEALLOCATE_TMGI, "{\"afId\":\"af1\",\"tmgis\":[" TMGI "]}", emsg);
    ogs_sbi_response_t *rsp;
    mbs_af_sc_result_t *res;

    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, "POST");
    UT_STR_EQUAL(req->h.uri, AF_API_ROOT "/3gpp-mbs-tmgi/v1/deallocate");
    AF_CONTAINS(req->http.content, "\"tmgis\"");
    ogs_sbi_request_free(req);

    /* the list names at least one TMGI and the AF is named */
    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_DEALLOCATE_TMGI, "{\"afId\":\"af1\",\"tmgis\":[]}", emsg));
    UT_PTR_NULL(build(MBS_AF_SC_OP_TMGI_DEALLOCATE_TMGI, "{\"tmgis\":[" TMGI "]}", emsg));

    rsp = af_test_response(204, NULL, NULL, NULL);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_DEALLOCATE_TMGI, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    UT_INT_EQUAL(res->status, 204);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    /* a 200 is not what the operation answers with */
    rsp = af_test_response(200, NULL, NULL, NULL);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_DEALLOCATE_TMGI, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

/*
 * Case 04d9b76d0082 (the AF side of the failure of a notification) and the application errors of the allocation
 * TS 29.522 V19.7.0 clause 5.19.7.3: "MBS_SERVICE_AREA_TOO_LARGE | 403 Forbidden | Indicates that the TMGI allocation request is rejected because the provided MBS Service Area cannot be supported by the network as it is too large to be served by a single MB-SMF."
 * TS 29.522 V19.7.0 clause 5.19.7.3: "MBS_SERVICE_AREA_NOT_SUPPORTED | 403 Forbidden | Indicates that the TMGI allocation request is rejected because the requested MBS Service Area is not supported (e.g., the MBS Service Area received from the AF cannot be covered by the service area(s) of any MB-SMF)."
 */
static bool test_the_application_errors_of_the_allocation_are_reported(unit_test_ctx *ctx)
{
    ogs_sbi_response_t *rsp = af_test_response(403, "application/problem+json", NULL,
        "{\"title\":\"Forbidden\",\"status\":403,\"cause\":\"MBS_SERVICE_AREA_TOO_LARGE\","
        "\"reducedMbsServArea\":" TAI_AREA "}");
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, NULL, rsp);

    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    UT_BOOL_TRUE(res->problem);
    UT_INT_EQUAL(res->status, 403);
    UT_STR_EQUAL(res->cause, "MBS_SERVICE_AREA_TOO_LARGE");
    /* the reduced area is kept for the AF to repeat the request with it */
    UT_PTR_NOT_NULL(cJSON_GetObjectItem(res->body, "reducedMbsServArea"));
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    rsp = af_test_response(403, "application/problem+json", NULL,
        "{\"title\":\"Forbidden\",\"status\":403,\"cause\":\"MBS_SERVICE_AREA_NOT_SUPPORTED\"}");
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    UT_STR_EQUAL(res->cause, "MBS_SERVICE_AREA_NOT_SUPPORTED");
    UT_PTR_NULL(cJSON_GetObjectItem(res->body, "reducedMbsServArea"));
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

/*
 * Case d7b619a40b29: the AF acknowledges the notification of the expiry with 204
 * TS 29.522 V19.7.0 clause 4.4.29.2.4: “Upon reception of this notification request, the AF shall acknowledge its successful reception by sending a Nnef_MBSTMGI_ExpiryNotify response message with an HTTP "204 No Content" status code.”
 */
static bool test_the_expiry_notification_is_acknowledged_with_204(unit_test_ctx *ctx)
{
    ogs_sbi_request_t *req = af_test_notification("POST", "application/json", "{\"tmgis\":[" TMGI "]}");
    cJSON *body = NULL;
    ogs_sbi_response_t *rsp = mbs_af_sc_notification_receive(MBS_AF_SC_CB_TMGI_TMGI_TIMER_EXPIRY_NOTIFICATION, req, &body);

    UT_PTR_NOT_NULL(rsp);
    UT_INT_EQUAL(rsp->status, 204);
    UT_PTR_NOT_NULL(body);
    UT_PTR_NOT_NULL(cJSON_GetObjectItem(body, "tmgis"));
    cJSON_Delete(body);
    ogs_sbi_response_free(rsp);
    ogs_sbi_request_free(req);
    return true;
}

/*
 * Case 04d9b76d0082: a notification that cannot be accepted is answered with an error status code
 * TS 29.522 V19.7.0 clause 4.4.29.2.4: "On failure, the AF shall take proper error handling actions, as specified in clause 5.19.7, and respond to the NEF with an appropriate error status code."
 */
static bool test_a_failed_expiry_notification_is_answered_with_an_error_status(unit_test_ctx *ctx)
{
    cJSON *body = NULL;
    ogs_sbi_request_t *req;
    ogs_sbi_response_t *rsp;

    /* the list of the TMGIs is mandatory and has at least one */
    req = af_test_notification("POST", "application/json", "{\"tmgis\":[]}");
    rsp = mbs_af_sc_notification_receive(MBS_AF_SC_CB_TMGI_TMGI_TIMER_EXPIRY_NOTIFICATION, req, &body);
    UT_PTR_NOT_NULL(rsp);
    UT_INT_EQUAL(rsp->status, 400);
    UT_PTR_NULL(body);
    ogs_sbi_response_free(rsp);
    ogs_sbi_request_free(req);

    req = af_test_notification("POST", "application/json", "{not json");
    rsp = mbs_af_sc_notification_receive(MBS_AF_SC_CB_TMGI_TMGI_TIMER_EXPIRY_NOTIFICATION, req, &body);
    UT_PTR_NOT_NULL(rsp);
    UT_INT_EQUAL(rsp->status, 400);
    ogs_sbi_response_free(rsp);
    ogs_sbi_request_free(req);

    req = af_test_notification("POST", "text/plain", "{\"tmgis\":[" TMGI "]}");
    rsp = mbs_af_sc_notification_receive(MBS_AF_SC_CB_TMGI_TMGI_TIMER_EXPIRY_NOTIFICATION, req, &body);
    UT_PTR_NOT_NULL(rsp);
    UT_INT_EQUAL(rsp->status, 415);
    ogs_sbi_response_free(rsp);
    ogs_sbi_request_free(req);

    req = af_test_notification("PUT", "application/json", "{\"tmgis\":[" TMGI "]}");
    rsp = mbs_af_sc_notification_receive(MBS_AF_SC_CB_TMGI_TMGI_TIMER_EXPIRY_NOTIFICATION, req, &body);
    UT_PTR_NOT_NULL(rsp);
    UT_INT_EQUAL(rsp->status, 405);
    ogs_sbi_response_free(rsp);
    ogs_sbi_request_free(req);
    return true;
}

static const unit_test_t tmgi_tests[] = {
    { .name = "nnef-mbstmgi: the allocation is a POST of a TmgiAllocRequest [6159a8bfe39b 13949ed3f334]",
      .fn = test_allocation_is_a_post_of_the_tmgi_alloc_request },
    { .name = "nnef-mbstmgi: the allocation needs afId and tmgiParams [c8183a06eea9 5d0e71ea5a82]",
      .fn = test_allocation_needs_the_af_id_and_the_tmgi_parameters },
    { .name = "nnef-mbstmgi: the allocation carries the notification URI when given [874fab72c9e7]",
      .fn = test_allocation_carries_the_notification_uri_when_given },
    { .name = "nnef-mbstmgi: the allocation takes one of the two forms of service area [bcc5496ea040]",
      .fn = test_allocation_takes_one_of_the_two_forms_of_service_area },
    { .name = "nnef-mbstmgi: a test notification is requested with its feature only [8ac3e0951651]",
      .fn = test_a_test_notification_is_requested_with_its_feature_only },
    { .name = "nnef-mbstmgi: Websocket delivery is requested with its feature only [586a50e8619f]",
      .fn = test_websocket_delivery_is_requested_with_its_feature_only },
    { .name = "nnef-mbstmgi: the allocation carries the supported features [58cdb160802b]",
      .fn = test_allocation_carries_the_supported_features },
    { .name = "nnef-mbstmgi: the 200 answer holds tmgiInfo and the common features [41a03f845f32 197acd169d68]",
      .fn = test_the_200_answer_holds_tmgi_info_and_the_common_features },
    { .name = "nnef-mbstmgi: the deallocation is a POST and is answered with 204 [efa82beb4857]",
      .fn = test_deallocation_is_a_post_and_is_answered_with_204 },
    { .name = "nnef-mbstmgi: the application errors of the allocation are reported",
      .fn = test_the_application_errors_of_the_allocation_are_reported },
    { .name = "nnef-mbstmgi: the expiry notification is acknowledged with 204 [d7b619a40b29]",
      .fn = test_the_expiry_notification_is_acknowledged_with_204 },
    { .name = "nnef-mbstmgi: a failed expiry notification is answered with an error status [04d9b76d0082]",
      .fn = test_a_failed_expiry_notification_is_answered_with_an_error_status },
};

__attribute__ ((constructor))
static void _init_tmgi_tests()
{
    size_t i;

    for (i = 0; i < sizeof(tmgi_tests) / sizeof(*tmgi_tests); i++) register_unit_test(&tmgi_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
