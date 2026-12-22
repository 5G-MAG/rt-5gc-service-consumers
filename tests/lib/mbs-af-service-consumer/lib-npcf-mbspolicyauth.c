/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF (or NEF, MBSF) as the consumer of Npcf_MBSPolicyAuthorization of the PCF.
 * Basis: 3GPP TS 29.537 V19.4.0, clauses 5.3.2 and 6.2.3.
 * Baseline: TS 29.537 V19.4.0 (the OpenAPI file of V19.3.0 is the same).
 */
#include <stdlib.h>
#include <string.h>

#include "af-test-util.h"
#include "unit-test.h"

#define CTXT_ID "5c8a1f27"
#define PCF_ROOT "https://pcf.example.com:7777"
#define CTXT_URI PCF_ROOT "/npcf-mbspolicyauth/v1/contexts/" CTXT_ID

static const char *session_ctxt =
    "{\"mbsSessionId\":{\"tmgi\":{\"mbsServiceId\":\"000001\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}},"
    "\"snssai\":{\"sst\":1},\"dnn\":\"mbs\"}";

static ogs_sbi_request_t *build(mbs_af_sc_op_id_t op, const char *target, const char *body_json, char *emsg)
{
    cJSON *body = body_json ? cJSON_Parse(body_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build(op, target, body, emsg, MBS_AF_SC_ERR_LEN);

    if (body) cJSON_Delete(body);
    return req;
}

/*
 * Cases 599cc35c1791, a2f241b3932a, 2872abb0c88f, 7f1995e9f4be, bded7ebf932b, 5f38abb12f51 and 0fbc0f9a3dca: the creation of an MBS Application Session Context
 * TS 29.537 V19.4.0 Table 6.2.3.1-1: "MBS Application Session Contexts | /contexts | POST | Create a new MBS Application Session Context."
 * TS 29.537 V19.4.0 Table 6.2.3.2.3.1-2: "MbsAppSessionCtxt | M | 1 | Contains the parameters to create an Individual MBS Application Session Context for MBS policy authorization."
 * TS 29.537 V19.4.0 clause 5.3.2.2.1: “The Npcf_MBSPolicyAuthorization_Create service operation enables an NF service consumer (e.g. AF, NEF, MBSF) to request the creation of an MBS Application Session Context at the PCF, for the purpose of requesting MBS policy authorization for a multicast or a broadcast MBS session.”
 * TS 29.537 V19.4.0 clause A.3: “summary: Request the creation of a new Individual MBS Application Session Context resource.”
 * TS 29.537 V19.4.0 clause A.3: “- MBS Application Session Contexts (Collection)”
 * TS 29.537 V19.4.0 clause A.3: “Represents the parameter of an MBS Application Session Context.”
 */
static bool test_create_is_a_post_on_the_contexts_collection(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, PCF_ROOT, session_ctxt, emsg);

    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, "POST");
    UT_STR_EQUAL(req->h.uri, PCF_ROOT "/npcf-mbspolicyauth/v1/contexts");
    UT_STR_EQUAL(af_test_header(req->http.headers, "Content-Type"), "application/json");
    UT_STR_NOT_NULL(req->http.content);
    AF_CONTAINS(req->http.content, "\"mbsSessionId\"");
    ogs_sbi_request_free(req);
    return true;
}

/* Case 2872abb0c88f: the MBS session identifier is mandatory
 * TS 29.537 V19.4.0 clause 5.3.2.2.2: “- the MBS session identifier, within the "mbsSessionId" attribute;”
 */
static bool test_create_without_mbs_session_id_is_refused(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, PCF_ROOT,
                                   "{\"dnn\":\"mbs\"}", emsg);

    UT_PTR_NULL(req);
    AF_CONTAINS(emsg, "mbsSessionId");
    return true;
}

/*
 * Cases 37d8ddd19acc, f1428ed808df, e21e1552be00, c45092323e5b, f4b1feb5603d and cb6a49778a1e: the 201 response carries the context and the Location of its resource
 * TS 29.537 V19.4.0 Table 6.2.3.2.3.1-3: "MbsAppSessionCtxt | M | 1 | 201 Created | Successful case. An Individual MBS Application Session Context resource is successfully created and a representation of the created resource is returned in the response body. A Location header field containing the URI of the created resource is also included."
 * TS 29.537 V19.4.0 Table 6.2.3.2.3.1-4: "Location | string | M | 1 | Contains the URI of the newly created resource, according to the structure: {apiRoot}/npcf-mbspolicyauth/<apiVersion>/contexts/{contextId}"
 * TS 29.537 V19.4.0 clause A.3: “and a representation of the created resource is returned.”
 * TS 29.537 V19.4.0 clause A.3: “Contains the URI of the newly created Individual MBS Application Session Context”
 * TS 29.537 V19.4.0 clause A.3: “Contains the identifier of the Individual MBS Application Session Context resource.”
 */
static bool test_201_gives_the_context_and_its_uri(unit_test_ctx *ctx)
{
    ogs_sbi_response_t *rsp = af_test_response(201, "application/json", CTXT_URI, session_ctxt);
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, NULL, rsp);

    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    UT_STR_EQUAL(res->location, CTXT_URI);
    UT_STR_EQUAL(res->resource_id, CTXT_ID);
    UT_PTR_NOT_NULL(res->body);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

static bool test_201_without_location_or_context_is_not_accepted(unit_test_ctx *ctx)
{
    ogs_sbi_response_t *rsp = af_test_response(201, "application/json", NULL, session_ctxt);
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, NULL, rsp);

    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    AF_CONTAINS(res->error, "Location");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    rsp = af_test_response(201, NULL, CTXT_URI, NULL);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

/*
 * Cases 7f8e8dae94d0, ee47079a9f1f, 3b83a86366ef, fafa80940808 and bdf1ebfe5735: the retrieval of an Individual MBS Application Session Context
 * TS 29.537 V19.4.0 Table 6.2.3.1-1: "Individual MBS Application Session Context | /contexts/{contextId} | GET | Retrieve an existing Individual MBS Application Session Context resource."
 * TS 29.537 V19.4.0 Table 6.2.3.3.3.1-3: "MbsAppSessionCtxt | M | 1 | 200 OK | Successful case. The requested Individual MBS Application Session Context resource is successfully returned."
 * TS 29.537 V19.4.0 clause A.3: “summary: Read an existing Individual MBS Application Session Context resource.”
 * TS 29.537 V19.4.0 clause A.3: “- Individual MBS Application Session Context (Document)”
 */
static bool test_get_targets_the_individual_context(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_POLICY_AUTH_GET_MBS_APP_SESSION_CTXT, CTXT_URI, NULL, emsg);
    ogs_sbi_response_t *rsp;
    mbs_af_sc_result_t *res;

    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, "GET");
    UT_STR_EQUAL(req->h.uri, CTXT_URI);
    UT_PTR_NULL(req->http.content);
    ogs_sbi_request_free(req);

    rsp = af_test_response(200, "application/json", NULL, session_ctxt);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_GET_MBS_APP_SESSION_CTXT, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    UT_PTR_NOT_NULL(res->body);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

/*
 * Cases d1b5851c90a7, 9d7eec230f67, 54ca311ee47b, 4c1b65ecefcf, d20452f59cb2 and 970f01e2520d: the modification, with an MbsAppSessionCtxtPatch
 * TS 29.537 V19.4.0 Table 6.2.3.1-1: "Individual MBS Application Session Context | /contexts/{contextId} | PATCH | Modify an existing Individual MBS Application Session Context resource."
 * TS 29.537 V19.4.0 Table 6.2.3.3.3.2-2: "MbsAppSessionCtxtPatch | M | 1 | Contains the parameters to request the modification of an existing Individual MBS Application Session Context resource."
 * TS 29.537 V19.4.0 clause 5.3.2.3.1: “The Npcf_MBSPolicyAuthorization_Update service operation enables an NF service consumer (e.g. AF, NEF, MBSF) to request the update of an existing MBS Application Session Context, for the purpose of requesting the authorization of updated MBS Service Information.”
 * TS 29.537 V19.4.0 clause A.3: “summary: Request the modification of an existing Individual MBS Application Session Context resource.”
 * TS 29.537 V19.4.0 clause A.3: “Represents the modifications to an existing MBS Application Session Context resource.”
 */
static bool test_patch_carries_a_merge_patch_of_the_service_information(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT, CTXT_URI,
                                   "{\"mbsServInfo\":{\"mbsSessionAmbr\":\"10 Mbps\"}}", emsg);

    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, "PATCH");
    UT_STR_EQUAL(req->h.uri, CTXT_URI);
    UT_STR_EQUAL(af_test_header(req->http.headers, "Content-Type"), "application/merge-patch+json");
    ogs_sbi_request_free(req);

    /* the PATCH without a body is not a request of the API */
    req = build(MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT, CTXT_URI, NULL, emsg);
    UT_PTR_NULL(req);
    return true;
}

/*
 * Cases 096eac999da8, 2e1cbe1b550e, f933376ba537 and 63b8f257add3: the PATCH is answered with the context (200) or with no content (204)
 * TS 29.537 V19.4.0 Table 6.2.3.3.3.2-3: "MbsAppSessionCtxt | M | 1 | 200 OK | Successful case. The corresponding Individual MBS Application Session Context resource is successfully modified and a representation of the updated resource is returned in the response body."
 * TS 29.537 V19.4.0 Table 6.2.3.3.3.2-3: "n/a | | | 204 No Content | Successful case. The corresponding Individual MBS Application Session Context resource is successfully modified and no content is returned in the response body."
 */
static bool test_patch_is_answered_with_200_or_204(unit_test_ctx *ctx)
{
    ogs_sbi_response_t *rsp = af_test_response(200, "application/json", NULL, session_ctxt);
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT, NULL, rsp);

    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    UT_PTR_NOT_NULL(res->body);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    rsp = af_test_response(204, NULL, NULL, NULL);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    UT_PTR_NULL(res->body);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

/*
 * Cases e08aaa1b1b6d, 2397b9993eb7, 27af2ce4dd56, b82628ae20cf and b42d877e90ea: the deletion
 * TS 29.537 V19.4.0 Table 6.2.3.1-1: "Individual MBS Application Session Context | /contexts/{contextId} | DELETE | Delete an existing Individual MBS Application Session Context resource."
 * TS 29.537 V19.4.0 clause 5.3.2.4.2: “1. In order to request the deletion of an existing MBS Application Session Context, the NF service consumer (e.g. AF, NEF, MBSF) shall send an HTTP DELETE request to the PCF targeting the URI of the corresponding "Individual MBS Application Session Context" resource.”
 * TS 29.537 V19.4.0 Table 6.2.3.3.3.3-3: "n/a | | | 204 No Content | Successful case. The corresponding Individual MBS Application Session Context resource is successfully deleted."
 * TS 29.537 V19.4.0 clause 5.3.2.4.1: “The Npcf_MBSPolicyAuthorization_Delete service operation enables an NF service consumer (e.g. AF, NEF, MBSF) to request the deletion of an existing MBS Application Session Context at the PCF.”
 * TS 29.537 V19.4.0 clause A.3: “summary: Request the deletion of an existing Individual MBS Application Session Context resource.”
 */
static bool test_delete_targets_the_individual_context_and_expects_204(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req = build(MBS_AF_SC_OP_POLICY_AUTH_DELETE_MBS_APP_SESSION_CTXT, CTXT_URI, NULL, emsg);
    ogs_sbi_response_t *rsp;
    mbs_af_sc_result_t *res;

    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, "DELETE");
    UT_STR_EQUAL(req->h.uri, CTXT_URI);
    ogs_sbi_request_free(req);

    rsp = af_test_response(204, NULL, NULL, NULL);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_DELETE_MBS_APP_SESSION_CTXT, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    /* a context that does not exist is answered with 404 and the application error of the clause */
    rsp = af_test_response(404, "application/problem+json", NULL,
                           "{\"title\":\"Not Found\",\"status\":404,\"cause\":\"MBS_SESSION_POL_AUTH_CTXT_NOT_FOUND\"}");
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_DELETE_MBS_APP_SESSION_CTXT, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    UT_BOOL_TRUE(res->problem);
    UT_STR_EQUAL(res->cause, "MBS_SESSION_POL_AUTH_CTXT_NOT_FOUND");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

/*
 * Cases 29c0db33f58f, facef46e1494 and 6c3d0bbc449b: the structure of the resource URIs
 * TS 29.537 V19.4.0 clause 6.2.3.1: "Figure 6.2.3.1-1 depicts the resource URIs structure for the Npcf_MBSPolicyAuthorization API."
 * TS 29.537 V19.4.0 Table 6.2.3.2.3.1-4: "Location | string | M | 1 | Contains the URI of the newly created resource, according to the structure: {apiRoot}/npcf-mbspolicyauth/<apiVersion>/contexts/{contextId}"
 * and case e4ca194fb72c: the scope of the access token is the name of the API, npcf-mbspolicyauth.
 */
static bool test_the_resource_uris_are_below_the_api_uri(unit_test_ctx *ctx)
{
    const mbs_af_sc_op_t *op = mbs_af_sc_op_get(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT);
    char *uri;
    ogs_sbi_request_t *req;

    UT_PTR_NOT_NULL(op);
    UT_STR_EQUAL(op->api_name, "npcf-mbspolicyauth");
    UT_STR_EQUAL(op->api_version, "v1");
    UT_STR_EQUAL(op->path, "/contexts");

    uri = mbs_af_sc_resource_uri(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, PCF_ROOT "/", CTXT_ID);
    UT_STR_EQUAL(uri, CTXT_URI);
    ogs_free(uri);

    op = mbs_af_sc_op_get(MBS_AF_SC_OP_POLICY_AUTH_GET_MBS_APP_SESSION_CTXT);
    UT_STR_EQUAL(op->path, "/contexts/{contextId}");
    op = mbs_af_sc_op_find("MBSPolicyAuthorization", "ModifyMBSAppSessionCtxt");
    UT_PTR_NOT_NULL(op);
    UT_STR_EQUAL(op->path, "/contexts/{contextId}");
    UT_STR_EQUAL(op->method, "PATCH");

    /* the bearer token of the API goes into the Authorization header */
    req = mbs_af_sc_request_build(MBS_AF_SC_OP_POLICY_AUTH_GET_MBS_APP_SESSION_CTXT, CTXT_URI, NULL, NULL, 0);
    UT_PTR_NOT_NULL(req);
    UT_BOOL_TRUE(mbs_af_sc_request_set_bearer(req, "abc.def"));
    UT_STR_EQUAL(af_test_header(req->http.headers, "Authorization"), "Bearer abc.def");
    ogs_sbi_request_free(req);
    return true;
}

/*
 * Case 5ed7a19b6d87: reqForLocDepMbs is part of a creation request only, and belongs to the AreaSessPolicy feature
 * TS 29.537 V19.4.0 Table 6.2.6.2.2-1: “reqForLocDepMbs | boolean | O | 0..1 | Indicates whether the request corresponds to a location-dependent MBS service, i.e.: - "true" means that the request corresponds to a location-dependent MBS service. - "false" means that the request does not correspond to a location-dependent MBS service. - When this attribute is not present, the default value is "false". This attribute may be present only in a request to create an MBS Application Session Context. It shall not be present otherwise. | AreaSessPolicy”
 */
static bool test_req_for_loc_dep_mbs_only_in_a_create_with_the_feature(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;
    /* feature 1 (AreaSessPolicy) announced: the last hex digit has bit 1 set */
    const char *with_feature =
        "{\"mbsSessionId\":{\"tmgi\":{\"mbsServiceId\":\"000001\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}},"
        "\"reqForLocDepMbs\":true,\"suppFeat\":\"1\"}";
    const char *without_feature =
        "{\"mbsSessionId\":{\"tmgi\":{\"mbsServiceId\":\"000001\",\"plmnId\":{\"mcc\":\"262\",\"mnc\":\"01\"}}},"
        "\"reqForLocDepMbs\":true}";

    req = build(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, PCF_ROOT, with_feature, emsg);
    UT_PTR_NOT_NULL(req);
    ogs_sbi_request_free(req);

    req = build(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, PCF_ROOT, without_feature, emsg);
    UT_PTR_NULL(req);
    AF_CONTAINS(emsg, "AreaSessPolicy");

    /* not in the modification */
    req = build(MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT, CTXT_URI, "{\"reqForLocDepMbs\":true}", emsg);
    UT_PTR_NULL(req);
    AF_CONTAINS(emsg, "reqForLocDepMbs");
    return true;
}

/*
 * Case 2b0e3597b29c: the Area Session Policy ID comes back in the response to a request for a location dependent MBS service
 * TS 29.537 V19.4.0 Table 6.2.6.2.2-1: “areaSessPolId | AreaSessionPolicyId | C | 0..1 | Contains the Area Session Policy ID. This attribute may be present only in the response to an MBS Application Session Context creation request. This attribute shall be present if the "reqForLocDepMbs" attribute was present and set to "true" in the corresponding request. | AreaSessPolicy”
 */
static bool test_area_session_policy_id_is_expected_for_a_location_dependent_request(unit_test_ctx *ctx)
{
    cJSON *request = cJSON_Parse("{\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}},"
                                 "\"reqForLocDepMbs\":true,\"suppFeat\":\"1\"}");
    const char *answer_without = "{\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}}}";
    const char *answer_with = "{\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}},\"areaSessPolId\":42}";
    ogs_sbi_response_t *rsp;
    mbs_af_sc_result_t *res;

    UT_PTR_NOT_NULL(request);

    rsp = af_test_response(201, "application/json", CTXT_URI, answer_without);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, request, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    AF_CONTAINS(res->error, "areaSessPolId");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    rsp = af_test_response(201, "application/json", CTXT_URI, answer_with);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, request, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    /* a request that did not ask for it gets none: the response without it is as good */
    cJSON_Delete(request);
    request = cJSON_Parse("{\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}}}");
    rsp = af_test_response(201, "application/json", CTXT_URI, answer_without);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, request, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    cJSON_Delete(request);

    /* neither is it part of a request */
    {
        char emsg[MBS_AF_SC_ERR_LEN];
        ogs_sbi_request_t *req = build(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, PCF_ROOT,
                                       "{\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}},\"areaSessPolId\":1}",
                                       emsg);
        UT_PTR_NULL(req);
        AF_CONTAINS(emsg, "areaSessPolId");
    }
    return true;
}

/*
 * The contactPcfInd of an update response tells the consumer that the PCF is to be contacted
 * TS 29.537 V19.4.0 Table 6.2.6.2.2-1: “contactPcfInd | boolean | O | 0..1 | Indicates whether the PCF shall be contacted or not, i.e.: - "true" means that the PCF shall be contacted. - "false" means that the PCF shall not be contacted. - When this attribute is not present, the default value is "false". This attribute may be present only in the response to an MBS Application Session Context update request. |”
 */
static bool test_contact_pcf_indication_is_for_the_update_response(unit_test_ctx *ctx)
{
    const char *ctxt = "{\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}},\"contactPcfInd\":true}";
    ogs_sbi_response_t *rsp = af_test_response(200, "application/json", NULL, ctxt);
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT, NULL, rsp);
    const cJSON *ind;

    UT_PTR_NOT_NULL(res);
    UT_BOOL_TRUE(res->success);
    ind = cJSON_GetObjectItemCaseSensitive(res->body, "contactPcfInd");
    UT_BOOL_TRUE(cJSON_IsTrue(ind));
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    /* the response to a creation does not have it */
    rsp = af_test_response(201, "application/json", CTXT_URI, ctxt);
    res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, NULL, rsp);
    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

/*
 * The 403 of an update carries the MbsExtProblemDetails with the acceptable MBS Service Information
 * TS 29.537 V19.4.0 clause 5.3.2.3.2: “- if the provided MBS Service Information is not authorized, the PCF shall reject the request with an HTTP "403 Forbidden" status code including the MbsExtProblemDetails data structure that shall contain:”
 */
static bool test_403_carries_the_acceptable_service_information(unit_test_ctx *ctx)
{
    ogs_sbi_response_t *rsp = af_test_response(403, "application/problem+json", NULL,
        "{\"title\":\"Forbidden\",\"status\":403,\"cause\":\"MBS_SERVICE_INFO_NOT_AUTHORIZED\","
        "\"accMaxMbsBw\":\"5 Mbps\"}");
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT, NULL, rsp);

    UT_PTR_NOT_NULL(res);
    UT_BOOL_FALSE(res->success);
    UT_BOOL_TRUE(res->problem);
    UT_STR_EQUAL(res->cause, "MBS_SERVICE_INFO_NOT_AUTHORIZED");
    UT_PTR_NOT_NULL(res->body);
    UT_PTR_NOT_NULL(cJSON_GetObjectItemCaseSensitive(res->body, "accMaxMbsBw"));
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);
    return true;
}

/*
 * Cases 0a6008038e4d, 1f96a259e2fd, a312a80a00a5 and 458b9274e831: the error status codes that every method has to handle
 * TS 29.537 V19.4.0 clause 6.2.3.2.3.1: “NOTE 1: The mandatory HTTP error status codes for the HTTP POST method listed in Table 5.2.7.1-1 of 3GPP TS 29.500 [4] also apply.”
 * TS 29.537 V19.4.0 clause 6.2.3.3.3.1: “NOTE 1: The mandatory HTTP error status codes for the HTTP GET method listed in Table 5.2.7.1-1 of 3GPP TS 29.500 [4] also apply.”
 * TS 29.537 V19.4.0 clause 6.2.3.3.3.2: “NOTE 1: The mandatory HTTP error status codes for the HTTP PATCH method listed in Table 5.2.7.1-1 of 3GPP TS 29.500 [4] also apply.”
 * TS 29.537 V19.4.0 clause 6.2.3.3.3.3: “NOTE 1: The mandatory HTTP error status codes for the HTTP DELETE method listed in Table 5.2.7.1-1 of 3GPP TS 29.500 [4] also apply.”
 * TS 29.500 V19.7.1 clause 5.2.7.1: “This means that all 3GPP NFs shall support the processing of the specific HTTP status code for the specific HTTP method, when received in a HTTP response message.”
 */
static bool test_the_mandatory_error_status_codes_of_each_method_are_handled(unit_test_ctx *ctx)
{
    static const struct {
        mbs_af_sc_op_id_t op;
        const char *method;
        const char *codes;      /* the M rows of the method in Table 5.2.7.1-1 of TS 29.500 */
    } methods[] = {
        {MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT, "POST", "400 401 403 404 411 413 415 429 500 502 503"},
        {MBS_AF_SC_OP_POLICY_AUTH_GET_MBS_APP_SESSION_CTXT, "GET", "400 401 403 404 406 429 500 502 503"},
        {MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT, "PATCH", "400 401 403 404 411 413 415 429 500 502 503"},
        {MBS_AF_SC_OP_POLICY_AUTH_DELETE_MBS_APP_SESSION_CTXT, "DELETE", "400 401 403 404 429 500 502 503"},
    };
    size_t m;

    for (m = 0; m < sizeof(methods) / sizeof(*methods); m++) {
        const mbs_af_sc_op_t *op = mbs_af_sc_op_get(methods[m].op);
        const char *p = methods[m].codes;

        UT_PTR_NOT_NULL(op);
        UT_STR_EQUAL(op->method, methods[m].method);
        while (*p) {
            char *end;
            int code = (int)strtol(p, &end, 10);
            char body[160];
            ogs_sbi_response_t *rsp;
            mbs_af_sc_result_t *res;

            /* ProblemDetails with the content type of the problem */
            snprintf(body, sizeof(body), "{\"title\":\"t\",\"status\":%d,\"cause\":\"AN_APPLICATION_ERROR\",\"detail\":\"d\"}", code);
            rsp = af_test_response(code, "application/problem+json", NULL, body);
            res = mbs_af_sc_response_handle(methods[m].op, NULL, rsp);
            UT_PTR_NOT_NULL(res);
            UT_BOOL_FALSE(res->success);
            UT_BOOL_FALSE(res->redirect);
            UT_INT_EQUAL(res->status, code);
            UT_BOOL_TRUE(res->problem);
            UT_STR_EQUAL(res->cause, "AN_APPLICATION_ERROR");
            UT_STR_EQUAL(res->detail, "d");
            mbs_af_sc_result_free(res);
            ogs_sbi_response_free(rsp);

            /* the status code alone */
            rsp = af_test_response(code, NULL, NULL, NULL);
            res = mbs_af_sc_response_handle(methods[m].op, NULL, rsp);
            UT_PTR_NOT_NULL(res);
            UT_BOOL_FALSE(res->success);
            UT_INT_EQUAL(res->status, code);
            UT_BOOL_FALSE(res->problem);
            mbs_af_sc_result_free(res);
            ogs_sbi_response_free(rsp);

            p = end;
            while (*p == ' ') p++;
        }
    }
    return true;
}

/*
 * Cases 1f96a259e2fd, a312a80a00a5 and 458b9274e831: an SCP may redirect the request, with a RedirectResponse
 * TS 29.537 V19.4.0 clause 6.2.3.3.3.1: “NOTE 2: The RedirectResponse data structure may be provided by an SCP (cf. clause 6.10.9.1 of 3GPP TS 29.500 [4]).”
 * TS 29.537 V19.4.0 clause 6.2.3.3.3.2: “NOTE 3: The RedirectResponse data structure may be provided by an SCP (cf. clause 6.10.9.1 of 3GPP TS 29.500 [4]).”
 * TS 29.537 V19.4.0 clause 6.2.3.3.3.3: “NOTE 3: The RedirectResponse data structure may be provided by an SCP (cf. clause 6.10.9.1 of 3GPP TS 29.500 [4]).”
 */
static bool test_the_redirections_of_an_scp_name_the_other_target(unit_test_ctx *ctx)
{
    static const mbs_af_sc_op_id_t ops[] = {
        MBS_AF_SC_OP_POLICY_AUTH_GET_MBS_APP_SESSION_CTXT,
        MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT,
        MBS_AF_SC_OP_POLICY_AUTH_DELETE_MBS_APP_SESSION_CTXT,
    };
    static const int codes[] = {307, 308};
    const char *other = "https://scp2.example.com:7777/npcf-mbspolicyauth/v1/contexts/" CTXT_ID;
    size_t i, c;

    for (i = 0; i < sizeof(ops) / sizeof(*ops); i++) {
        for (c = 0; c < 2; c++) {
            ogs_sbi_response_t *rsp = af_test_response(codes[c], "application/json", other,
                                                       "{\"cause\":\"SCP_REDIRECTION\",\"targetScp\":\"https://scp2.example.com:7777\"}");
            mbs_af_sc_result_t *res = mbs_af_sc_response_handle(ops[i], NULL, rsp);

            UT_PTR_NOT_NULL(res);
            UT_BOOL_FALSE(res->success);
            UT_BOOL_TRUE(res->redirect);
            UT_BOOL_FALSE(res->problem);
            UT_INT_EQUAL(res->status, codes[c]);
            UT_STR_EQUAL(res->redirect_uri, other);
            UT_STR_EQUAL(res->cause, "SCP_REDIRECTION");
            mbs_af_sc_result_free(res);
            ogs_sbi_response_free(rsp);
        }
    }
    return true;
}

#define PCF_TEST(func, title) \
    static const unit_test_t func##_desc = { .name = "npcf-mbspolicyauth: " title, .fn = func };

PCF_TEST(test_create_is_a_post_on_the_contexts_collection,
         "the creation is a POST on the contexts collection with an MbsAppSessionCtxt [599cc35c1791 a2f241b3932a 2872abb0c88f]")
PCF_TEST(test_create_without_mbs_session_id_is_refused,
         "a creation without mbsSessionId is not built [2872abb0c88f]")
PCF_TEST(test_201_gives_the_context_and_its_uri,
         "a 201 gives the context and the URI of its resource [37d8ddd19acc f1428ed808df]")
PCF_TEST(test_201_without_location_or_context_is_not_accepted,
         "a 201 without Location or body is not accepted [37d8ddd19acc f1428ed808df]")
PCF_TEST(test_get_targets_the_individual_context,
         "the retrieval is a GET on the individual context [7f8e8dae94d0 ee47079a9f1f]")
PCF_TEST(test_patch_carries_a_merge_patch_of_the_service_information,
         "the modification is a PATCH with an MbsAppSessionCtxtPatch [d1b5851c90a7 9d7eec230f67 54ca311ee47b]")
PCF_TEST(test_patch_is_answered_with_200_or_204,
         "a PATCH is answered with 200 and the context, or 204 [096eac999da8 2e1cbe1b550e]")
PCF_TEST(test_delete_targets_the_individual_context_and_expects_204,
         "the deletion is a DELETE on the individual context answered with 204 [e08aaa1b1b6d 2397b9993eb7 27af2ce4dd56]")
PCF_TEST(test_the_resource_uris_are_below_the_api_uri,
         "the resources are below the API URI npcf-mbspolicyauth/v1 [29c0db33f58f facef46e1494 6c3d0bbc449b e4ca194fb72c]")
PCF_TEST(test_req_for_loc_dep_mbs_only_in_a_create_with_the_feature,
         "reqForLocDepMbs is only in a creation, with the AreaSessPolicy feature [5ed7a19b6d87]")
PCF_TEST(test_area_session_policy_id_is_expected_for_a_location_dependent_request,
         "the Area Session Policy ID is expected for a location dependent request [2b0e3597b29c]")
PCF_TEST(test_contact_pcf_indication_is_for_the_update_response,
         "contactPcfInd is read from an update response only")
PCF_TEST(test_403_carries_the_acceptable_service_information,
         "a 403 carries the MbsExtProblemDetails")
PCF_TEST(test_the_mandatory_error_status_codes_of_each_method_are_handled,
         "the mandatory error status codes of each method are handled [0a6008038e4d 1f96a259e2fd a312a80a00a5 458b9274e831]")
PCF_TEST(test_the_redirections_of_an_scp_name_the_other_target,
         "the redirections of an SCP name the other target [1f96a259e2fd a312a80a00a5 458b9274e831]")

__attribute__ ((constructor))
static void _init_npcf_mbspolicyauth_tests()
{
    register_unit_test(&test_create_is_a_post_on_the_contexts_collection_desc);
    register_unit_test(&test_create_without_mbs_session_id_is_refused_desc);
    register_unit_test(&test_201_gives_the_context_and_its_uri_desc);
    register_unit_test(&test_201_without_location_or_context_is_not_accepted_desc);
    register_unit_test(&test_get_targets_the_individual_context_desc);
    register_unit_test(&test_patch_carries_a_merge_patch_of_the_service_information_desc);
    register_unit_test(&test_patch_is_answered_with_200_or_204_desc);
    register_unit_test(&test_delete_targets_the_individual_context_and_expects_204_desc);
    register_unit_test(&test_the_resource_uris_are_below_the_api_uri_desc);
    register_unit_test(&test_req_for_loc_dep_mbs_only_in_a_create_with_the_feature_desc);
    register_unit_test(&test_area_session_policy_id_is_expected_for_a_location_dependent_request_desc);
    register_unit_test(&test_contact_pcf_indication_is_for_the_update_response_desc);
    register_unit_test(&test_403_carries_the_acceptable_service_information_desc);
    register_unit_test(&test_the_mandatory_error_status_codes_of_each_method_are_handled_desc);
    register_unit_test(&test_the_redirections_of_an_scp_name_the_other_target_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
