/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF as the consumer of Nmbsf_MBSUserService of the MBSF: the MBS User Services.
 * Basis: 3GPP TS 29.580 V19.6.0, clauses 5.2.2 and 6.1.
 * Baseline: TS 29.580 V19.6.0
 */
#include <string.h>

#include "af-op-util.h"

#define US_REQ "{\"extServiceIds\":[\"urn:ext:1\"],\"servType\":\"MULTICAST\",\"servClass\":\"urn:class:1\"," \
               "\"servAnnModes\":[\"VIA_MBS_5\"],\"servNameDescs\":[{\"language\":\"en\",\"servName\":\"News\"}]}"
#define US_LIST "[" US_REQ "]"
#define US_PATCH "{\"mainServLang\":\"en\"}"
#define MBSF_US_URI AF_API_ROOT "/nmbsf-mbs-us/v1/mbs-user-services/r1"

static ogs_sbi_request_t *build(mbs_af_sc_op_id_t op, const char *target, const char *body_json, char *emsg)
{
    cJSON *body = body_json ? cJSON_Parse(body_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build(op, target, body, emsg, MBS_AF_SC_ERR_LEN);

    if (body) cJSON_Delete(body);
    return req;
}

/*
 * Case 7863de208685: the creation of an MBS User Service is a POST of the MBSUserService on the collection, with the
 * attributes that the clause lists
 * TS 29.580 V19.6.0 clause 5.2.2.2.2: “1. In order to request the creation of a new MBS User Service, the NF service consumer (e.g. AF, NEF) shall send an HTTP POST request message to the MBSF targeting the "MBS User Services" collection resource, with the request body containing the MBSUserService data structure which shall include:”
 * TS 29.580 V19.6.0 clause 5.2.2.2.2: “- a list of external service identifier(s), within the "extServiceIds" attribute;”
 * TS 29.580 V19.6.0 clause 5.2.2.2.2: “- the service type, within the the "servType" attribute;”
 * TS 29.580 V19.6.0 clause 5.2.2.2.2: “- the service class, within the "servClass" attribute;”
 * TS 29.580 V19.6.0 clause 5.2.2.2.2: “- the supported MBS User Service Announcement mode(s), within the "servAnnModes" attribute;”
 * TS 29.580 V19.6.0 clause 5.2.2.2.2: “- one or several set(s) of per language service name and/or service description, within the "servNameDescs" attribute; and”
 */
static bool test_create_is_a_post_of_the_user_service_with_its_attributes(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_MBSF_USER_SERVICE_CREATE_MBS_USER_SERVICE, "POST", "/mbs-user-services", "application/json", US_REQ, 201, US_REQ, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_BOOL_TRUE(run_op_case(&c));
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"servType\":\"MULTICAST\",\"servClass\":\"urn:class:1\",\"servAnnModes\":[\"VIA_MBS_5\"],"
                      "\"servNameDescs\":[{\"language\":\"en\",\"servName\":\"News\"}]}", emsg));
    AF_CONTAINS(emsg, "extServiceIds");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"extServiceIds\":[\"urn:ext:1\"],\"servClass\":\"urn:class:1\",\"servAnnModes\":[\"VIA_MBS_5\"],"
                      "\"servNameDescs\":[{\"language\":\"en\",\"servName\":\"News\"}]}", emsg));
    AF_CONTAINS(emsg, "servType");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"extServiceIds\":[\"urn:ext:1\"],\"servType\":\"MULTICAST\",\"servAnnModes\":[\"VIA_MBS_5\"],"
                      "\"servNameDescs\":[{\"language\":\"en\",\"servName\":\"News\"}]}", emsg));
    AF_CONTAINS(emsg, "servClass");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"extServiceIds\":[\"urn:ext:1\"],\"servType\":\"MULTICAST\",\"servClass\":\"urn:class:1\","
                      "\"servNameDescs\":[{\"language\":\"en\",\"servName\":\"News\"}]}", emsg));
    AF_CONTAINS(emsg, "servAnnModes");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"extServiceIds\":[\"urn:ext:1\"],\"servType\":\"MULTICAST\",\"servClass\":\"urn:class:1\","
                      "\"servAnnModes\":[\"VIA_MBS_5\"]}", emsg));
    AF_CONTAINS(emsg, "servNameDescs");
    return true;
}

/*
 * Case a25a624a9188: the update is a PUT of the MBSUserService or a PATCH of the MBSUserServicePatch, and the type of the
 * service is not changed
 * TS 29.580 V19.6.0 clause 5.2.2.4.2: “1. In order to request the update or modification of an existing MBS User Service, the NF service consumer (e.g. AF, NEF) shall send an HTTP PUT or PATCH request message targeting the corresponding "Individual MBS User Service" resource, with the request body containing the MBSUserService data structure (when HTTP PUT is used) or the MBSUserServicePatch data structure (when HTTP PATCH is used).”
 * TS 29.580 V19.6.0 clause 5.2.2.4.2: “Only the "servType" attribute shall not be updated.”
 */
static bool test_update_is_a_put_or_a_patch_without_the_service_type(unit_test_ctx *ctx)
{
    op_case_t put = {MBS_AF_SC_OP_MBSF_USER_SERVICE_UPDATE_IND_MBS_USER_SERVICE, "PUT", "/mbs-user-services/{mbsUserServId}", "application/json", US_REQ, 200, US_REQ, 204, false, true};
    op_case_t patch = {MBS_AF_SC_OP_MBSF_USER_SERVICE_MODIFY_IND_MBS_USER_SERVICE, "PATCH", "/mbs-user-services/{mbsUserServId}", "application/merge-patch+json", US_PATCH, 200, US_REQ, 204, false, true};
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    UT_BOOL_TRUE(run_op_case(&put));
    UT_BOOL_TRUE(run_op_case(&patch));
    /* the patch removes an attribute with null, and does not carry the service type */
    req = build(patch.op, MBSF_US_URI, "{\"mainServLang\":null}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"mainServLang\":null");
    ogs_sbi_request_free(req);
    UT_PTR_NULL(build(patch.op, MBSF_US_URI, "{\"servType\":\"BROADCAST\"}", emsg));
    return true;
}

/*
 * The retrieval of the MBS User Services, of one of them, and the deletion of one of them
 * TS 29.580 V19.6.0 clause 5.2.2.3.2: “1. In order to retrieve the properties of an existing MBS User Service, the NF service consumer (e.g. AF, NEF) shall send an HTTP GET request message targeting the corresponding "Individual MBS User Service" resource, using the URI "{apiRoot}/nmbsf-mbs-us/<apiVersion>/mbs-user-services/{mbsUserServId}", as shown in step 1 of figure 5.2.2.3.2-1.”
 * TS 29.580 V19.6.0 clause 5.2.2.5.2: “1. In order to request the deletion of an existing MBS User Service, the NF service consumer (e.g. AF, NEF) shall send an HTTP DELETE request message targeting the corresponding "Individual MBS User Service" resource.”
 */
static bool test_retrieve_and_delete_address_the_individual_user_service(unit_test_ctx *ctx)
{
    op_case_t all = {MBS_AF_SC_OP_MBSF_USER_SERVICE_RETRIEVE_MBS_USER_SERVICES, "GET", "/mbs-user-services", NULL, NULL, 200, US_LIST, 0, false, true};
    op_case_t one = {MBS_AF_SC_OP_MBSF_USER_SERVICE_RETRIEVE_IND_MBS_USER_SERVICE, "GET", "/mbs-user-services/{mbsUserServId}", NULL, NULL, 200, US_REQ, 0, false, true};
    op_case_t del = {MBS_AF_SC_OP_MBSF_USER_SERVICE_DELETE_IND_MBS_USER_SERVICE, "DELETE", "/mbs-user-services/{mbsUserServId}", NULL, NULL, 204, NULL, 0, false, true};

    UT_BOOL_TRUE(run_op_case(&all));
    UT_BOOL_TRUE(run_op_case(&one));
    UT_BOOL_TRUE(run_op_case(&del));
    return true;
}

/*
 * Cases 80ff73e06991 and 028472ee4406: the scope of the access token is the API level scope, nmbsf-mbs-us
 * TS 29.580 V19.6.0 clause A.2: “#When the Nmbsf_MBSUserService API is consumed by a trusted or internal AF, then the”
 * TS 29.580 V19.6.0 clause A.2: “When the Nmbsf_MBSUserService API is consumed by a trusted or internal AF, then”
 */
static bool test_the_scope_of_the_access_token_is_the_api(unit_test_ctx *ctx)
{
    mbs_af_sc_op_id_t ops[] = {
        MBS_AF_SC_OP_MBSF_USER_SERVICE_RETRIEVE_MBS_USER_SERVICES,
        MBS_AF_SC_OP_MBSF_USER_SERVICE_CREATE_MBS_USER_SERVICE,
        MBS_AF_SC_OP_MBSF_USER_SERVICE_UPDATE_IND_MBS_USER_SERVICE,
        MBS_AF_SC_OP_MBSF_USER_SERVICE_DELETE_IND_MBS_USER_SERVICE,
    };
    size_t i;
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;
    cJSON *body;

    for (i = 0; i < sizeof(ops) / sizeof(*ops); i++) {
        const mbs_af_sc_op_t *op = mbs_af_sc_op_get(ops[i]);

        UT_PTR_NOT_NULL(op);
        UT_STR_EQUAL(op->api_name, "nmbsf-mbs-us");
        UT_STR_EQUAL(op->api_version, "v1");
    }
    body = cJSON_Parse(US_REQ);
    req = mbs_af_sc_request_build(MBS_AF_SC_OP_MBSF_USER_SERVICE_CREATE_MBS_USER_SERVICE, AF_API_ROOT, body, emsg, sizeof(emsg));
    cJSON_Delete(body);
    UT_PTR_NOT_NULL(req);
    UT_BOOL_TRUE(mbs_af_sc_request_set_bearer(req, "abc.def"));
    UT_STR_EQUAL(af_test_header(req->http.headers, "Authorization"), "Bearer abc.def");
    ogs_sbi_request_free(req);
    return true;
}

static const unit_test_t nmbsf_mbsuserservice_tests[] = {
    { .name = "nmbsf-mbsuserservice: create is a post of the user service with its attributes [7863de208685]",
      .fn = test_create_is_a_post_of_the_user_service_with_its_attributes },
    { .name = "nmbsf-mbsuserservice: update is a put or a patch without the service type [a25a624a9188]",
      .fn = test_update_is_a_put_or_a_patch_without_the_service_type },
    { .name = "nmbsf-mbsuserservice: retrieve and delete address the individual user service",
      .fn = test_retrieve_and_delete_address_the_individual_user_service },
    { .name = "nmbsf-mbsuserservice: the scope of the access token is the API [80ff73e06991 028472ee4406]",
      .fn = test_the_scope_of_the_access_token_is_the_api },
};

__attribute__ ((constructor))
static void _init_nmbsf_mbsuserservice_tests()
{
    size_t i;

    for (i = 0; i < sizeof(nmbsf_mbsuserservice_tests) / sizeof(*nmbsf_mbsuserservice_tests); i++) register_unit_test(&nmbsf_mbsuserservice_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
