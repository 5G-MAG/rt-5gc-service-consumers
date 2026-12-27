/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF as the consumer of Nbsf_Management_Discovery of the BSF: the PCF for an MBS Session.
 * Basis: 3GPP TS 29.521 V19.7.0, clause 4.2.4.4.
 * Baseline: TS 29.521 V19.7.0
 */
#include <string.h>

#include "af-test-util.h"
#include "unit-test.h"

#define BSF_ROOT "https://bsf.example.com:7777"
#define MBS_SESSION_ID "{\"tmgi\":{\"mbsServiceId\":\"000001\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}}"
#define BINDING "{\"mbsSessionId\":" MBS_SESSION_ID ",\"pcfFqdn\":\"pcf.example.com\"," \
                "\"pcfId\":\"4ec1d7d7-0f3a-4a3e-9a0b-8d1f5a3c2b11\"}"

static ogs_sbi_request_t *build_query(const char *query_json, char *emsg)
{
    cJSON *query = query_json ? cJSON_Parse(query_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build_query(MBS_AF_SC_OP_BSF_GET_PCF_MBS_BINDING, BSF_ROOT, NULL, query,
                                                           emsg, MBS_AF_SC_ERR_LEN);

    if (query) cJSON_Delete(query);
    return req;
}

/*
 * Case a27be060f993: the discovery is a GET of the PCF for an MBS Session Bindings, with the MBS session identifier
 * in the query parameter mbs-session-id (the JSON text of the identifier, percent-encoded)
 * TS 29.521 V19.7.0 clause 4.2.4.4: “1. The NF service consumer (e.g. NEF, MBSF, AF) shall invoke the Nbsf_Management_Discovery service operation to obtain from the BSF the addressing information of the selected PCF for an MBS Session. The NF service consumer shall send for this purpose an HTTP GET request targeting the "PCF for an MBS Session Bindings" resource URI, i.e. "{apiRoot}/nbsf-management/<apiVersion>/pcf-mbs-bindings", which shall include the following query parameters:”
 * TS 29.521 V19.7.0 clause 4.2.4.4: “- the identifier of the MBS Session to which the requested MBS Session binding is related, within the "mbs-session-id" query parameter; and”
 */
static bool test_discovery_is_a_get_with_the_mbs_session_id_in_the_query(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    /* the percent-encoded JSON text of the identifier */
    const char *expected_uri = BSF_ROOT "/nbsf-management/v1/pcf-mbs-bindings?mbs-session-id="
        "%7B%22tmgi%22%3A%7B%22mbsServiceId%22%3A%22000001%22%2C%22plmnId%22%3A%7B%22mcc%22%3A%22262%22%2C%22mnc%22%3A%2201%22%7D%7D%7D";
    ogs_sbi_request_t *req = build_query("{\"mbs-session-id\":" MBS_SESSION_ID "}", emsg);

    if (!req) fprintf(stderr, "request not built: %s\n", emsg);
    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, "GET");
    UT_PTR_NULL(req->http.content);
    UT_STR_EQUAL(req->h.uri, expected_uri);
    ogs_sbi_request_free(req);

    /* the supported features, that are optional, are one more parameter */
    req = build_query("{\"mbs-session-id\":" MBS_SESSION_ID ",\"supp-feat\":\"3\"}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->h.uri, "&supp-feat=%223%22");
    ogs_sbi_request_free(req);

    /* a session that is identified by a source specific multicast address */
    req = build_query("{\"mbs-session-id\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}}}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->h.uri, "mbs-session-id=%7B%22ssm%22");
    ogs_sbi_request_free(req);
    return true;
}

/*
 * Case a27be060f993: a request without the MBS session identifier is not sent, nor one with a parameter that the
 * operation does not have, nor with an identifier that is no MBS session identifier
 * TS 29.521 V19.7.0 clause 4.2.4.4: “If an invalid combination of query parameters (i.e. a combination without MBS Session Id) is contained in the request URI, the BSF shall respond with an HTTP "400 Bad Request" error code containing "MANDATORY_QUERY_PARAM_MISSING" as application error within the ProblemDetails IE.”
 */
static bool test_discovery_without_the_mbs_session_id_is_not_sent(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_PTR_NULL(build_query(NULL, emsg));
    AF_CONTAINS(emsg, "mbs-session-id");
    UT_PTR_NULL(build_query("{\"supp-feat\":\"3\"}", emsg));
    AF_CONTAINS(emsg, "mbs-session-id");
    UT_PTR_NULL(build_query("{\"mbs-session-id\":" MBS_SESSION_ID ",\"ue-ipv4-addr\":\"10.0.0.1\"}", emsg));
    AF_CONTAINS(emsg, "ue-ipv4-addr");
    UT_PTR_NULL(build_query("{\"mbs-session-id\":{\"tmgi\":{\"mbsServiceId\":\"zz\"}}}", emsg));
    AF_CONTAINS(emsg, "mbs-session-id");
    return true;
}

/*
 * Case a27be060f993: the answer is the matching bindings, or an empty array if there is none
 * TS 29.521 V19.7.0 clause 4.2.4.4: “- if there is no PCF binding information for an MBS Session matching the received query parameters, the BSF shall respond with an HTTP "200 OK" response with an empty array (i.e. "[ ]" in JSON).”
 */
static bool test_discovery_is_answered_with_the_bindings_or_an_empty_array(unit_test_ctx *ctx)
{
    ogs_sbi_response_t *rsp = af_test_response(200, "application/json", NULL, "[" BINDING "]");
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_BSF_GET_PCF_MBS_BINDING, NULL, rsp);

    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    UT_PTR_NOT_NULL(res->body);
    UT_INT_EQUAL(cJSON_GetArraySize(res->body), 1);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    rsp = af_test_response(200, "application/json", NULL, "[]");
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_BSF_GET_PCF_MBS_BINDING, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    UT_PTR_NOT_NULL(res->body);
    UT_INT_EQUAL(cJSON_GetArraySize(res->body), 0);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    /* a binding that is no PcfMbsBinding is not accepted */
    rsp = af_test_response(200, "application/json", NULL, "[{\"pcfIpEndPoints\":[]}]");
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_BSF_GET_PCF_MBS_BINDING, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

/*
 * Case a27be060f993: the errors of the BSF, with their application errors, and the redirections
 * TS 29.521 V19.7.0 clause 4.2.4.4: “If more than one Individual PCF for an MBS Session Binding resources are found, the BSF shall respond with an HTTP "400 Bad Request" error code containing "MULTIPLE_BINDING_INFO_FOUND" as application error within the ProblemDetails IE.”
 * TS 29.521 V19.7.0 clause 4.2.4.4: “If the "PCF for an MBS Session Bindings" resource does not exist, the BSF shall respond with a "404 Not Found" HTTP error code.”
 */
static bool test_discovery_errors_give_their_application_error(unit_test_ctx *ctx)
{
    static const char *causes[] = {"MANDATORY_QUERY_PARAM_MISSING", "MULTIPLE_BINDING_INFO_FOUND"};
    int codes[] = {307, 308}, i;
    char body[160];
    ogs_sbi_response_t *rsp;
    mbs_af_sc_result_t *res;

    for (i = 0; i < 2; i++) {
        snprintf(body, sizeof(body), "{\"title\":\"Bad Request\",\"status\":400,\"cause\":\"%s\"}", causes[i]);
        rsp = af_test_response(400, "application/problem+json", NULL, body);
        res = mbs_af_sc_response_handle(MBS_AF_SC_OP_BSF_GET_PCF_MBS_BINDING, NULL, rsp);
        UT_PTR_NOT_NULL(res);
        UT_BOOL_FALSE(res->success);
        UT_BOOL_TRUE(res->problem);
        UT_STR_EQUAL(res->cause, causes[i]);
        mbs_af_sc_result_free(res);
        ogs_sbi_response_free(rsp);
    }
    rsp = af_test_response(404, "application/problem+json", NULL, "{\"title\":\"Not Found\",\"status\":404}");
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_BSF_GET_PCF_MBS_BINDING, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    UT_INT_EQUAL(res->status, 404);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    for (i = 0; i < 2; i++) {
        rsp = af_test_response(codes[i], NULL, "https://bsf2.example.com:7777/nbsf-management/v1/pcf-mbs-bindings", NULL);
        res = mbs_af_sc_response_handle(MBS_AF_SC_OP_BSF_GET_PCF_MBS_BINDING, NULL, rsp);
        UT_PTR_NOT_NULL(res);
        UT_BOOL_TRUE(res->redirect);
        UT_BOOL_FALSE(res->success);
        mbs_af_sc_result_free(res);
        ogs_sbi_response_free(rsp);
    }
    return true;
}

static const unit_test_t nbsf_management_tests[] = {
    { .name = "nbsf-management: the discovery is a get with the mbs session id in the query [a27be060f993]",
      .fn = test_discovery_is_a_get_with_the_mbs_session_id_in_the_query },
    { .name = "nbsf-management: a discovery without the mbs session id is not sent [a27be060f993]",
      .fn = test_discovery_without_the_mbs_session_id_is_not_sent },
    { .name = "nbsf-management: the discovery is answered with the bindings or an empty array [a27be060f993]",
      .fn = test_discovery_is_answered_with_the_bindings_or_an_empty_array },
    { .name = "nbsf-management: the errors of the discovery give their application error [a27be060f993]",
      .fn = test_discovery_errors_give_their_application_error },
};

__attribute__ ((constructor))
static void _init_nbsf_management_tests()
{
    size_t i;

    for (i = 0; i < sizeof(nbsf_management_tests) / sizeof(*nbsf_management_tests); i++) register_unit_test(&nbsf_management_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
