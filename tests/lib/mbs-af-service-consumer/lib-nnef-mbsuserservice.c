/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF as the consumer of Nnef_MBSUserService of the NEF: the MBS User Services.
 * Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.29.5 and 5.26.
 * Baseline: TS 29.522 V19.7.0
 */
#include <string.h>

#include "af-op-util.h"

#define US_REQ "{\"extServiceIds\":[\"urn:ext:1\"],\"servType\":\"MULTICAST\",\"servClass\":\"urn:class:1\"," \
               "\"servAnnModes\":[\"VIA_MBS_5\"],\"servNameDescs\":[{\"language\":\"en\",\"servName\":\"News\"}]}"
#define US_LIST "[" US_REQ "]"
#define US_PATCH "{\"mainServLang\":\"en\"}"

static ogs_sbi_request_t *build(mbs_af_sc_op_id_t op, const char *target, const char *body_json, char *emsg)
{
    cJSON *body = body_json ? cJSON_Parse(body_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build(op, target, body, emsg, MBS_AF_SC_ERR_LEN);

    if (body) cJSON_Delete(body);
    return req;
}

/*
 * The retrieval of all the active MBS User Services is a GET of the collection
 * Cases: 4684704d1943
 * TS 29.522 V19.7.0 clause 5.26.2.2.3.1: "This method allows an AF to retrieve all the active MBS User Service resources at the NEF."
 */
static bool test_retrieve_all_is_a_get_of_the_collection(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_USER_SERVICE_RETRIEVE_MBS_USER_SERVICES, "GET", "/mbs-user-services", NULL, NULL, 200, US_LIST, 0, false, true};

    return run_op_case(&c);
}

/*
 * The creation of an MBS User Service is a POST of the MBSUserService on the collection
 * Cases: 792ef3213286 53fc7b78f590 188dabe89ab9 92825dd31172 d78e20ffd4de ce9a6e364874 15c599bfd70f fc26331fb714 96140c3e779c
 * TS 29.522 V19.7.0 clause 4.4.29.5.1: "The procedures described in the clauses below are used by an external/untrusted AF (e.g. MBS Application Provider that lies outside the trusted DN) to manage MBS User Services via the NEF, i.e. create, retrieve, update and delete an MBS User Service, as defined in 3GPP TS 26.502 [65]."
 * TS 29.522 V19.7.0 clause 4.4.29.5.2: "This procedure is used by an AF to request the creation of a new MBS User Service at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.5.2: “In order to request the creation of an MBS User Service, an AF shall send a Nnef_MBSUserService_Create request to the NEF using the HTTP POST method and targeting the "MBS User Services" collection resource, with the request message body including the MBSUserService data structure, as specified in”
 * TS 29.522 V19.7.0 clause 5.26.2.2.3.2: "This method enables an AF to request the creation of an MBS User Service resource at the NEF."
 * TS 29.522 V19.7.0 clause 5.26.2.2.3.2: "This method shall support the URI query parameters specified in table 5.26.2.2.3.2-1."
 * TS 29.522 V19.7.0 clause 5.26.2.2.3.2: "This method shall support the request data structures specified in table 5.26.2.2.3.2-2 and the response data structures and response codes specified in table 5.26.2.2.3.2-3."
 * TS 29.522 V19.7.0 clause 5.26.2.2.3.2: "MBSUserService | M | 1 | Contains the parameters to request the creation of a new MBS User Service at the NEF."
 * TS 29.522 V19.7.0 clause 5.26.2.2.3.2: “MBSUserService | M | 1 | 201 Created | Successful case. A new MBS User Service is successfully created and a representation of the created Individual MBS User Service resource is returned. An HTTP "Location" header th”
 * TS 29.522 V19.7.0 clause 5.26.2.2.3.2: "Location | string | M | 1 | Contains the URI of the newly created resource, according to the structure: {apiRoot}/3gpp-mbs-us/v1/mbs-user-services/{mbsUserServId}"
 */
static bool test_create_is_a_post_of_the_user_service(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_USER_SERVICE_CREATE_MBS_USER_SERVICE, "POST", "/mbs-user-services", "application/json", US_REQ, 201, US_REQ, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_BOOL_TRUE(run_op_case(&c));
    /* the service has identifiers, a type, a class, announcement modes and names */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"servType\":\"MULTICAST\",\"servClass\":\"urn:class:1\",\"servAnnModes\":[\"VIA_MBS_5\"],"
                      "\"servNameDescs\":[{\"language\":\"en\",\"servName\":\"News\"}]}", emsg));
    AF_CONTAINS(emsg, "extServiceIds");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"extServiceIds\":[\"urn:ext:1\"],\"servType\":\"MULTICAST\",\"servClass\":\"urn:class:1\","
                      "\"servAnnModes\":[\"VIA_MBS_5\"],\"servNameDescs\":[{\"language\":\"en\"}]}", emsg));
    return true;
}

/*
 * The retrieval of an MBS User Service is a GET of the Individual MBS User Service
 * Cases: a925b0feb11e 056bdf3230e9 f352d08a7ea5 b88ff8d84780 04b452e871ee cc48342c6e1c
 * TS 29.522 V19.7.0 clause 4.4.29.5.3: "This procedure is used by an AF to request the retrieval of an existing MBS User Service at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.5.3: “In order to request the retrieval of an existing MBS User Service, an AF shall send a Nnef_MBSUserService_Retrieve request using the HTTP GET method and targeting the URI of the concerned "Individual MBS User Service" resource, as specified in clause 5.26.2.3.3.1.”
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.1: "This method allows an AF to retrieve an existing Individual MBS User Service resource at the NEF."
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.1: "This method shall support the URI query parameters specified in table 5.26.2.3.3.1-1."
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.1: "This method shall support the request data structures specified in table 5.26.2.3.3.1-2 and the response data structures and response codes specified in table 5.26.2.3.3.1-3."
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.1: "MBSUserService | M | 1 | 200 OK | Successful case. The requested Individual MBS User Service resource is successfully returned."
 */
static bool test_retrieve_is_a_get_of_the_individual_user_service(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_USER_SERVICE_RETRIEVE_INDIV_MBS_USER_SERVICE, "GET", "/mbs-user-services/{mbsUserServId}", NULL, NULL, 200, US_REQ, 0, false, true};

    return run_op_case(&c);
}

/*
 * The update of an MBS User Service is a PUT of the MBSUserService
 * Cases: 4939e851582f 29bbd889f3f2 8f0adde0d335
 * TS 29.522 V19.7.0 clause 4.4.29.5.4: "This procedure is used by an AF to request the update/modification of an existing MBS User Service at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.5.4: “In order to request the update of an existing MBS User Service, an AF shall send a Nnef_MBSUserService_Update request using the HTTP PUT method and targeting the URI of the corresponding "Individual MBS User Service" resource, with the request body including the MBSUserService data structure, as sp”
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.2: "This method enables an AF to request the update of an existing Individual MBS User Service resource at the NEF."
 */
static bool test_update_is_a_put_of_the_user_service(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_USER_SERVICE_UPDATE_INDIV_MBS_USER_SERVICE, "PUT", "/mbs-user-services/{mbsUserServId}", "application/json", US_REQ, 200, US_REQ, 204, false, true};

    return run_op_case(&c);
}

/*
 * The modification of an MBS User Service is a PATCH of the MBSUserServicePatch
 * Cases: 18ff11919e94 920cc8f563de
 * TS 29.522 V19.7.0 clause 4.4.29.5.4: “In order to request the modification of an existing MBS User Service, an AF shall send a Nnef_MBSUserService_Update request using the HTTP PATCH method and targeting the URI of the corresponding "Individual MBS User Service" resource, with the request body including the MBSUserServicePatch data str”
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.3: "This method enables an AF to request the modification of an existing Individual MBS User Service resource at the NEF."
 */
static bool test_modify_is_a_patch_of_the_user_service(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_USER_SERVICE_MODIFY_INDIV_MBS_USER_SERVICE, "PATCH", "/mbs-user-services/{mbsUserServId}", "application/merge-patch+json", US_PATCH, 200, US_REQ, 204, false, true};
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    UT_BOOL_TRUE(run_op_case(&c));
    /* a merge patch removes an attribute with null, and the identifier of the service is not patched */
    req = build(c.op, AF_API_ROOT "/3gpp-mbs-us/v1/mbs-user-services/r1", "{\"mainServLang\":null}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"mainServLang\":null");
    ogs_sbi_request_free(req);
    UT_PTR_NULL(build(c.op, AF_API_ROOT "/3gpp-mbs-us/v1/mbs-user-services/r1", "{\"servType\":\"BROADCAST\"}", emsg));
    return true;
}

/*
 * The deletion of an MBS User Service is a DELETE of the Individual MBS User Service
 * Cases: afc76538de69 893b8ed66f6a 04e5cf2bb819 a9911af82384 bd77e123910f 0a6843aa3054
 * TS 29.522 V19.7.0 clause 4.4.29.5.5: "This procedure is used by an AF to request the deletion of an existing MBS User Service at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.5.5: “In order to request the deletion of an existing MBS User Service, an AF shall send a Nnef_MBSUserService_Delete request using the HTTP DELETE method and targeting the URI of the concerned "Individual MBS User Service" resource, as specified in clause 5.26.2.3.3.4.”
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.4: "This method enables an AF to request the deletion of an existing Individual MBS User Service resource at the NEF."
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.4: "This method shall support the URI query parameters specified in table 5.26.2.3.3.4-1."
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.4: "This method shall support the request data structures specified in table 5.26.2.3.3.4-2 and the response data structures and response codes specified in table 5.26.2.3.3.4-3."
 * TS 29.522 V19.7.0 clause 5.26.2.3.3.4: "n/a | | | 204 No Content | Successful response. The Individual MBS User Service resource is successfully deleted."
 */
static bool test_delete_is_a_delete_of_the_individual_user_service(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_USER_SERVICE_DELETE_INDIV_MBS_USER_SERVICE, "DELETE", "/mbs-user-services/{mbsUserServId}", NULL, NULL, 204, NULL, 0, false, true};

    return run_op_case(&c);
}

static const unit_test_t nnef_mbsuserservice_tests[] = {
    { .name = "nnef-mbsuserservice: retrieve all is a get of the collection [4684704d1943]",
      .fn = test_retrieve_all_is_a_get_of_the_collection },
    { .name = "nnef-mbsuserservice: create is a post of the user service [792ef3213286 53fc7b78f590]",
      .fn = test_create_is_a_post_of_the_user_service },
    { .name = "nnef-mbsuserservice: retrieve is a get of the individual user service [a925b0feb11e 056bdf3230e9]",
      .fn = test_retrieve_is_a_get_of_the_individual_user_service },
    { .name = "nnef-mbsuserservice: update is a put of the user service [4939e851582f 29bbd889f3f2]",
      .fn = test_update_is_a_put_of_the_user_service },
    { .name = "nnef-mbsuserservice: modify is a patch of the user service [18ff11919e94 920cc8f563de]",
      .fn = test_modify_is_a_patch_of_the_user_service },
    { .name = "nnef-mbsuserservice: delete is a delete of the individual user service [afc76538de69 893b8ed66f6a]",
      .fn = test_delete_is_a_delete_of_the_individual_user_service },
};

__attribute__ ((constructor))
static void _init_nnef_mbsuserservice_tests()
{
    size_t i;

    for (i = 0; i < sizeof(nnef_mbsuserservice_tests) / sizeof(*nnef_mbsuserservice_tests); i++) register_unit_test(&nnef_mbsuserservice_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
