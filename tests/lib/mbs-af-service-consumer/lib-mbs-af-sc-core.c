/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The parts of the MBS AF service consumer library that do not belong to one API: the check of a body against the data
 * types of the OpenAPI files, the supported features, the handling of a redirection and of an error response.
 */
#include <string.h>

#include "af-test-util.h"
#include "unit-test.h"

static const mbs_af_sc_node_t *request_node(mbs_af_sc_op_id_t op)
{
    return mbs_af_sc_op_get(op)->request_body;
}

static bool check(const mbs_af_sc_node_t *node, const char *json_text, char *emsg)
{
    cJSON *json = cJSON_Parse(json_text);
    bool ok = mbs_af_sc_schema_check(node, json, emsg, MBS_AF_SC_ERR_LEN);

    cJSON_Delete(json);
    return ok;
}

static bool test_schema_checks_mandatory_attributes_and_types(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    const mbs_af_sc_node_t *node = request_node(MBS_AF_SC_OP_TMGI_DEALLOCATE_TMGI);

    UT_BOOL_TRUE(check(node, "{\"afId\":\"af1\",\"tmgis\":[{\"mbsServiceId\":\"000001\","
                             "\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}]}", emsg));

    /* a mandatory attribute is missing */
    UT_BOOL_FALSE(check(node, "{\"tmgis\":[{\"mbsServiceId\":\"000001\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}]}",
                        emsg));
    AF_CONTAINS(emsg, "afId");
    /* the list has at least one entry */
    UT_BOOL_FALSE(check(node, "{\"afId\":\"af1\",\"tmgis\":[]}", emsg));
    AF_CONTAINS(emsg, "tmgis");
    /* a wrong type, and a value that the pattern of the data type does not allow */
    UT_BOOL_FALSE(check(node, "{\"afId\":1,\"tmgis\":[]}", emsg));
    UT_BOOL_FALSE(check(node, "{\"afId\":\"af1\",\"tmgis\":[{\"mbsServiceId\":\"zz\","
                              "\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}]}", emsg));
    AF_CONTAINS(emsg, "mbsServiceId");
    /* a body that is not an object */
    UT_BOOL_FALSE(check(node, "[1]", emsg));
    return true;
}

static bool test_schema_checks_that_one_of_the_alternative_attributes_is_present(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    const mbs_af_sc_node_t *node = request_node(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT);

    /* the identifier of an MBS session carries a TMGI or an SSM address (anyOf in TS 29.571 MbsSessionId) */
    UT_BOOL_TRUE(check(node, "{\"mbsSessionId\":{\"tmgi\":{\"mbsServiceId\":\"000001\","
                             "\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}}}", emsg));
    UT_BOOL_TRUE(check(node, "{\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},"
                             "\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}}}", emsg));
    UT_BOOL_FALSE(check(node, "{\"mbsSessionId\":{}}", emsg));
    AF_CONTAINS(emsg, "mbsSessionId");
    return true;
}

static bool test_merge_patch_accepts_null_and_requires_nothing(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    const mbs_af_sc_node_t *node = request_node(MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT);
    cJSON *patch = cJSON_Parse("{\"mbsServInfo\":null}");
    ogs_sbi_request_t *req;

    UT_PTR_NOT_NULL(patch);
    UT_BOOL_TRUE(mbs_af_sc_schema_check_merge_patch(node, patch, emsg, sizeof(emsg)));
    req = mbs_af_sc_request_build(MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT,
                                  "https://pcf.example.com/npcf-mbspolicyauth/v1/contexts/1", patch, emsg,
                                  sizeof(emsg));
    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->http.content, "{\"mbsServInfo\":null}");
    ogs_sbi_request_free(req);
    cJSON_Delete(patch);
    return true;
}

static bool test_features_are_read_from_the_end_of_the_string(unit_test_ctx *ctx)
{
    /*
     * TS 29.571 V19.8.0 clause 5.2.2: "The most significant character representing the highest-numbered features shall
     * appear first in the string, and the character representing features 1 to 4 shall appear last in the string."
     */
    UT_BOOL_TRUE(mbs_af_sc_feature_supported("1", 1));
    UT_BOOL_FALSE(mbs_af_sc_feature_supported("1", 2));
    UT_BOOL_TRUE(mbs_af_sc_feature_supported("2", 2));
    UT_BOOL_TRUE(mbs_af_sc_feature_supported("8", 4));
    UT_BOOL_TRUE(mbs_af_sc_feature_supported("10", 5));
    UT_BOOL_FALSE(mbs_af_sc_feature_supported("10", 1));
    UT_BOOL_TRUE(mbs_af_sc_feature_supported("A3", 8));
    UT_BOOL_FALSE(mbs_af_sc_feature_supported("", 1));
    UT_BOOL_FALSE(mbs_af_sc_feature_supported(NULL, 1));
    return true;
}

static bool test_a_redirection_has_to_name_the_new_target(unit_test_ctx *ctx)
{
    ogs_sbi_response_t *rsp = af_test_response(307, NULL, "https://nef2.example.com/3gpp-mbs-tmgi/v1/allocate", NULL);
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, NULL, rsp);

    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    UT_BOOL_TRUE(res->redirect);
    UT_STR_EQUAL(res->redirect_uri, "https://nef2.example.com/3gpp-mbs-tmgi/v1/allocate");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    rsp = af_test_response(308, NULL, NULL, NULL);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    AF_CONTAINS(res->error, "Location");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

static bool test_an_unlisted_error_status_still_gives_the_application_error(unit_test_ctx *ctx)
{
    ogs_sbi_response_t *rsp = af_test_response(502, "application/problem+json", NULL,
                                               "{\"title\":\"Bad Gateway\",\"cause\":\"SYSTEM_FAILURE\","
                                               "\"detail\":\"no MB-SMF\"}");
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, NULL, rsp);

    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    UT_BOOL_TRUE(res->problem);
    UT_STR_EQUAL(res->cause, "SYSTEM_FAILURE");
    UT_STR_EQUAL(res->detail, "no MB-SMF");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

static bool test_a_request_is_refused_for_the_wrong_target_or_body(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    cJSON *body = cJSON_Parse("{\"afId\":\"a\"}");

    /* an individual resource is addressed by its own URI, not by the apiRoot */
    UT_PTR_NULL(mbs_af_sc_request_build(MBS_AF_SC_OP_POLICY_AUTH_DELETE_MBS_APP_SESSION_CTXT, "pcf.example.com", NULL,
                                        emsg, sizeof(emsg)));
    AF_CONTAINS(emsg, "URI of the resource");
    /* a DELETE has no body */
    UT_PTR_NULL(mbs_af_sc_request_build(MBS_AF_SC_OP_POLICY_AUTH_DELETE_MBS_APP_SESSION_CTXT,
                                        "https://pcf.example.com/npcf-mbspolicyauth/v1/contexts/1", body, emsg,
                                        sizeof(emsg)));
    AF_CONTAINS(emsg, "no request body");
    UT_PTR_NULL(mbs_af_sc_request_build(MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI, NULL, body, emsg, sizeof(emsg)));
    cJSON_Delete(body);
    UT_PTR_NULL(mbs_af_sc_op_get((mbs_af_sc_op_id_t)-1));
    UT_PTR_NULL(mbs_af_sc_op_find("MBSTMGI", "NoSuchOperation"));
    return true;
}

static const unit_test_t core_tests[] = {
    { .name = "mbs-af-sc: the schema check refuses a missing attribute, a wrong type, an empty list and a bad pattern",
      .fn = test_schema_checks_mandatory_attributes_and_types },
    { .name = "mbs-af-sc: the schema check wants one of the alternative attributes",
      .fn = test_schema_checks_that_one_of_the_alternative_attributes_is_present },
    { .name = "mbs-af-sc: a merge patch accepts null and requires nothing",
      .fn = test_merge_patch_accepts_null_and_requires_nothing },
    { .name = "mbs-af-sc: the supported features are read from the end of the string",
      .fn = test_features_are_read_from_the_end_of_the_string },
    { .name = "mbs-af-sc: a redirection has to name the new target",
      .fn = test_a_redirection_has_to_name_the_new_target },
    { .name = "mbs-af-sc: an unlisted error status still gives the application error",
      .fn = test_an_unlisted_error_status_still_gives_the_application_error },
    { .name = "mbs-af-sc: a request is refused for a wrong target or body",
      .fn = test_a_request_is_refused_for_the_wrong_target_or_body },
};

__attribute__ ((constructor))
static void _init_core_tests()
{
    size_t i;

    for (i = 0; i < sizeof(core_tests) / sizeof(*core_tests); i++) register_unit_test(&core_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
