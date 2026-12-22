/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF as the consumer of Nmbsf_MBSUserDataIngestSession of the MBSF: the MBS User Data Ingest Sessions and their
 * MBS Distribution Sessions.
 * Basis: 3GPP TS 29.580 V19.6.0, clauses 5.3.2 and 6.2.
 * Baseline: TS 29.580 V19.6.0
 */
#include <string.h>

#include "af-op-util.h"

#define PKT_SESSION "{\"distrMethod\":\"PACKET\",\"maxContBitRate\":\"1 Mbps\"}"
#define UD_REQ "{\"mbsUserServId\":\"us1\",\"mbsDisSessInfos\":{\"d1\":" PKT_SESSION "}}"
#define UD_LIST "[" UD_REQ "]"
#define UD_PATCH "{\"mbsDisSessInfos\":{\"d1\":{\"distrMethod\":\"PACKET\",\"maxContBitRate\":\"2 Mbps\"}}}"
#define MBSF_UD_URI AF_API_ROOT "/nmbsf-mbs-ud-ingest/v1/sessions/r1"

/* the object method session with an operating mode, an acquisition method and the object acquisition identifiers */
#define OBJ_SESSION(MODE, METHOD, IDS, EXTRA) \
    "{\"distrMethod\":\"OBJECT\",\"maxContBitRate\":\"1 Mbps\",\"objDistrInfo\":{\"operatingMode\":\"" MODE "\"," \
    "\"objAcqMethod\":\"" METHOD "\",\"objAcqIds\":[" IDS "]" EXTRA "}}"
#define OBJ_REQ(SESSION) "{\"mbsUserServId\":\"us1\",\"mbsDisSessInfos\":{\"d1\":" SESSION "}}"
#define URL1 "\"https://as.example.com/o1\""
#define URL2 "\"https://as.example.com/o2\""

static ogs_sbi_request_t *build(mbs_af_sc_op_id_t op, const char *target, const char *body_json, char *emsg)
{
    cJSON *body = body_json ? cJSON_Parse(body_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build(op, target, body, emsg, MBS_AF_SC_ERR_LEN);

    if (body) cJSON_Delete(body);
    return req;
}

/*
 * Case cf8a35258711: the creation of an MBS User Data Ingest Session is a POST of the MBSUserDataIngSession on the
 * collection, with the parent service and the Distribution Sessions
 * TS 29.580 V19.6.0 clause 5.3.2.2.2: “1. In order to create a new MBS User Data Ingest Session, including a set of subordinate MBS Distribution Session(s), the NF service consumer (e.g. AF, NEF) shall send an HTTP POST request message targeting the "MBS User Data Ingest Sessions" collection resource, with the request body containing the MBSUserDataIngSession data structure that shall include:”
 * TS 29.580 V19.6.0 clause 5.3.2.2.2: “- the identifier of the parent MBS User Service, within the "mbsUserServId" attribute;”
 * TS 29.580 V19.6.0 clause 5.3.2.2.2: “- one or several MBS Distribution Session(s), within the "mbsDisSessInfos" attribute; and”
 */
static bool test_create_is_a_post_of_the_ingest_session_with_its_distribution_sessions(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_MBSF_UD_INGEST_CREATE_MBS_USER_DATA_ING_SESSION, "POST", "/sessions", "application/json", UD_REQ, 201, UD_REQ, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_BOOL_TRUE(run_op_case(&c));
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsDisSessInfos\":{\"d1\":" PKT_SESSION "}}", emsg));
    AF_CONTAINS(emsg, "mbsUserServId");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsUserServId\":\"us1\"}", emsg));
    AF_CONTAINS(emsg, "mbsDisSessInfos");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsUserServId\":\"us1\",\"mbsDisSessInfos\":{}}", emsg));
    return true;
}

/*
 * Case 1036669a3099: the update is a PUT of the MBSUserDataIngSession, or a PATCH of the MBSUserDataIngSessionPatchEnh
 * TS 29.580 V19.6.0 clause 5.3.2.4.2: “1. In order to request the update or modification of an existing MBS User Data Ingest Session and potentially also its set of subordinate MBS Distribution Session(s), the NF service consumer (e.g. AF, NEF) shall send an HTTP PUT or PATCH request message targeting the corresponding "Individual MBS User Data Ingest Session" resource, with the request body containing the MBSUserDataIngSession data structure (for an HTTP PUT request) or the MBSUserDataIngSessionPatchEnh data structure (for an HTTP PATCH request).”
 */
static bool test_update_is_a_put_or_a_patch_of_the_ingest_session(unit_test_ctx *ctx)
{
    op_case_t put = {MBS_AF_SC_OP_MBSF_UD_INGEST_UPDATE_IND_MBS_USER_DATA_ING_SESSION, "PUT", "/sessions/{sessionId}", "application/json", UD_REQ, 200, UD_REQ, 204, false, true};
    op_case_t patch = {MBS_AF_SC_OP_MBSF_UD_INGEST_MODIFY_IND_MBS_USER_DATA_ING_SESSION, "PATCH", "/sessions/{sessionId}", "application/merge-patch+json", UD_PATCH, 200, UD_REQ, 204, false, true};

    UT_BOOL_TRUE(run_op_case(&put));
    UT_BOOL_TRUE(run_op_case(&patch));
    return true;
}

/*
 * Cases 923e763535e7 and bbe70720e611: a Distribution Session is added with a key that no Distribution Session of the
 * parent session has
 * TS 29.580 V19.6.0 clause 5.3.2.4.2: “As part of an MBS User Data Ingest Session update/modification procedure, the AF may also add new MBS Distribution Session(s) and/or remove existing MBS Distribution Session(s). In order to do so:”
 * TS 29.580 V19.6.0 clause 5.3.2.4.2: “- if a new MBS Distribution Session shall be created, the AF shall include its properties encoded using the MBSDistributionSessionInfo data structure as a new map entry within the "mbsDisSessInfos" attribute with a newly assigned string-based map key that shall be unique within the scope of the parent MBS User Data Ingest Session; and”
 */
static bool test_a_new_distribution_session_has_a_new_key(unit_test_ctx *ctx)
{
    cJSON *map = cJSON_Parse("{\"d1\":{},\"d2\":{},\"x1\":{}}");
    char *key;
    char patch[256], emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    UT_PTR_NOT_NULL(map);
    key = mbs_af_sc_map_new_key(map, "d");
    UT_STR_EQUAL(key, "d3");
    ogs_free(key);
    key = mbs_af_sc_map_new_key(map, "x");
    UT_STR_EQUAL(key, "x2");
    ogs_free(key);
    key = mbs_af_sc_map_new_key(map, "n");
    UT_STR_EQUAL(key, "n1");
    ogs_free(key);
    /* the first session of a service has the first key */
    key = mbs_af_sc_map_new_key(NULL, "d");
    UT_STR_EQUAL(key, "d1");
    ogs_free(key);

    /* the new entry is added by a patch with that key, next to the ones that are there already */
    key = mbs_af_sc_map_new_key(map, "d");
    snprintf(patch, sizeof(patch), "{\"mbsDisSessInfos\":{\"%s\":" PKT_SESSION "}}", key);
    req = build(MBS_AF_SC_OP_MBSF_UD_INGEST_MODIFY_IND_MBS_USER_DATA_ING_SESSION, MBSF_UD_URI, patch, emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"d3\":{");
    AF_CONTAINS(req->http.content, "\"distrMethod\":\"PACKET\"");
    ogs_sbi_request_free(req);
    ogs_free(key);
    cJSON_Delete(map);
    return true;
}

/*
 * Case 1ea08bcc0a72: a Distribution Session is deleted with its map entry set to null, under the key of its creation
 * TS 29.580 V19.6.0 clause 5.3.2.4.2: “- if an existing MBS Distribution Session shall be deleted, the AF shall include the corresponding map entry set to the value "NULL" within the "mbsDisSessInfos" attribute with the map key set to its string-based map key provisioned during the request that initially created the MBS Distribution Session.”
 */
static bool test_a_distribution_session_is_deleted_with_a_null_entry(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    req = build(MBS_AF_SC_OP_MBSF_UD_INGEST_MODIFY_IND_MBS_USER_DATA_ING_SESSION, MBSF_UD_URI,
                "{\"mbsDisSessInfos\":{\"d1\":null,\"d2\":" PKT_SESSION "}}", emsg);
    if (!req) fprintf(stderr, "request not built: %s\n", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"d1\":null");
    AF_CONTAINS(req->http.content, "\"d2\":{");
    ogs_sbi_request_free(req);
    return true;
}

/*
 * Case 0c8065ddd841: the object acquisition identifiers follow from the operating mode and the acquisition method
 * TS 29.580 V19.6.0 clause 6.2.6.2.5: “NOTE 4: The value of the "objAcqIds" attribute shall be determined based on clause 6.1 of 3GPP TS 26.502 [15].”
 * TS 29.580 V19.6.0 clause 6.2.6.2.5: “NOTE 2: When the "objAcqMethod" attribute is set to "PULL", this attribute may be provided by the AF during the creation and/or update/modification of the corresponding MBS User Data Ingest Session.”
 * TS 26.502 V19.6.0 clause 6.1: “When the pull-based object acquisition method is provisioned, the MBS Distribution Session parameters (see table 4.5.6-2) shall cite a set of one or more object URLs as Object acquisition identifiers.”
 * TS 26.502 V19.6.0 clause 6.1: “When the push-based object acquisition method is provisioned, the set of Object acquisition identifiers shall be empty.”
 */
static bool test_the_object_acquisition_identifiers_of_a_single_object_session(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    mbs_af_sc_op_id_t create = MBS_AF_SC_OP_MBSF_UD_INGEST_CREATE_MBS_USER_DATA_ING_SESSION;
    ogs_sbi_request_t *req;

    /* pull: the URLs of the objects, and the object ingest base URL that the AF provides */
    req = build(create, AF_API_ROOT, OBJ_REQ(OBJ_SESSION("SINGLE", "PULL", URL1 "," URL2, ",\"objIngUri\":\"https://as.example.com/\"")), emsg);
    if (!req) fprintf(stderr, "request not built: %s\n", emsg);
    UT_PTR_NOT_NULL(req);
    ogs_sbi_request_free(req);
    UT_PTR_NULL(build(create, AF_API_ROOT, OBJ_REQ(OBJ_SESSION("SINGLE", "PULL", "", "")), emsg));
    AF_CONTAINS(emsg, "objAcqIds");

    /* push: none */
    req = build(create, AF_API_ROOT, OBJ_REQ(OBJ_SESSION("SINGLE", "PUSH", "", "")), emsg);
    if (!req) fprintf(stderr, "request not built: %s\n", emsg);
    UT_PTR_NOT_NULL(req);
    ogs_sbi_request_free(req);
    UT_PTR_NULL(build(create, AF_API_ROOT, OBJ_REQ(OBJ_SESSION("SINGLE", "PUSH", URL1, "")), emsg));
    AF_CONTAINS(emsg, "objAcqIds");
    return true;
}

/*
 * Case 0c8065ddd841: one manifest for a collection and for a carousel, entry points for streaming
 * TS 26.502 V19.6.0 clause 6.1: “When the push-based object acquisition method is provisioned, the object manifest (only) shall be pushed to the MBSTF; the objects referenced by the object manifest shall be pulled.”
 * TS 26.502 V19.6.0 clause 6.1: “the MBS Distribution Session parameters (see table 4.5.6-2) shall cite a single Application Service Entry Point URL of each type in Object acquisition identifiers”
 */
static bool test_the_object_acquisition_identifiers_of_the_other_operating_modes(unit_test_ctx *ctx)
{
    static const char *modes[] = {"COLLECTION", "CAROUSEL"};
    static const char *methods[] = {"PULL", "PUSH"};
    mbs_af_sc_op_id_t create = MBS_AF_SC_OP_MBSF_UD_INGEST_CREATE_MBS_USER_DATA_ING_SESSION;
    char emsg[MBS_AF_SC_ERR_LEN], body[512];
    ogs_sbi_request_t *req;
    size_t m, a;

    for (m = 0; m < 2; m++) {
        for (a = 0; a < 2; a++) {
            snprintf(body, sizeof(body), OBJ_REQ("{\"distrMethod\":\"OBJECT\",\"maxContBitRate\":\"1 Mbps\",\"objDistrInfo\":"
                     "{\"operatingMode\":\"%s\",\"objAcqMethod\":\"%s\",\"objAcqIds\":[" URL1 "]}}"), modes[m], methods[a]);
            req = build(create, AF_API_ROOT, body, emsg);
            if (!req) fprintf(stderr, "request not built: %s\n", emsg);
            UT_PTR_NOT_NULL(req);
            ogs_sbi_request_free(req);

            snprintf(body, sizeof(body), OBJ_REQ("{\"distrMethod\":\"OBJECT\",\"maxContBitRate\":\"1 Mbps\",\"objDistrInfo\":"
                     "{\"operatingMode\":\"%s\",\"objAcqMethod\":\"%s\",\"objAcqIds\":[" URL1 "," URL2 "]}}"), modes[m], methods[a]);
            UT_PTR_NULL(build(create, AF_API_ROOT, body, emsg));
            AF_CONTAINS(emsg, "objAcqIds");

            snprintf(body, sizeof(body), OBJ_REQ("{\"distrMethod\":\"OBJECT\",\"maxContBitRate\":\"1 Mbps\",\"objDistrInfo\":"
                     "{\"operatingMode\":\"%s\",\"objAcqMethod\":\"%s\",\"objAcqIds\":[]}}"), modes[m], methods[a]);
            UT_PTR_NULL(build(create, AF_API_ROOT, body, emsg));
            AF_CONTAINS(emsg, "objAcqIds");
        }
    }
    /* streaming: the entry point(s), for both acquisition methods */
    req = build(create, AF_API_ROOT, OBJ_REQ(OBJ_SESSION("STREAMING", "PUSH", URL1 "," URL2, "")), emsg);
    UT_PTR_NOT_NULL(req);
    ogs_sbi_request_free(req);
    UT_PTR_NULL(build(create, AF_API_ROOT, OBJ_REQ(OBJ_SESSION("STREAMING", "PULL", "", "")), emsg));
    AF_CONTAINS(emsg, "objAcqIds");
    /* the same rule for the PUT of a session and for a patch of one of its entries */
    UT_PTR_NULL(build(MBS_AF_SC_OP_MBSF_UD_INGEST_UPDATE_IND_MBS_USER_DATA_ING_SESSION, MBSF_UD_URI, OBJ_REQ(OBJ_SESSION("COLLECTION", "PULL", "", "")), emsg));
    UT_PTR_NULL(build(MBS_AF_SC_OP_MBSF_UD_INGEST_MODIFY_IND_MBS_USER_DATA_ING_SESSION, MBSF_UD_URI,
                      "{\"mbsDisSessInfos\":{\"d1\":" OBJ_SESSION("CAROUSEL", "PULL", URL1 "," URL2, "") "}}", emsg));
    return true;
}

/*
 * The retrieval and the deletion of the sessions, and the status subscriptions
 * TS 29.580 V19.6.0 clause 5.3.2.3.2: “1. In order to retrieve the properties of an existing MBS User Data Ingest Session, the NF service consumer (e.g. AF, NEF) shall send an HTTP GET request message targeting the corresponding "Individual MBS User Data Ingest Session" resource.”
 * TS 29.580 V19.6.0 clause 5.3.2.5.2: “1. In order to request the deletion of an existing MBS User Data Ingest Session along with its subordinate MBS Distribution Session(s), the NF service consumer (e.g. AF, NEF) shall send an HTTP DELETE request message targeting the corresponding "Individual MBS User Data Ingest Session" resource.”
 */
static bool test_retrieve_and_delete_address_the_individual_ingest_session(unit_test_ctx *ctx)
{
    op_case_t all = {MBS_AF_SC_OP_MBSF_UD_INGEST_RETRIEVE_MBS_USER_DATA_ING_SESSIONS, "GET", "/sessions", NULL, NULL, 200, UD_LIST, 0, false, true};
    op_case_t one = {MBS_AF_SC_OP_MBSF_UD_INGEST_RETRIEVE_IND_MBS_USER_DATA_ING_SESSION, "GET", "/sessions/{sessionId}", NULL, NULL, 200, UD_REQ, 0, false, true};
    op_case_t del = {MBS_AF_SC_OP_MBSF_UD_INGEST_DELETE_IND_MBS_USER_DATA_ING_SESSION, "DELETE", "/sessions/{sessionId}", NULL, NULL, 204, NULL, 0, false, true};

    UT_BOOL_TRUE(run_op_case(&all));
    UT_BOOL_TRUE(run_op_case(&one));
    UT_BOOL_TRUE(run_op_case(&del));
    return true;
}

/*
 * Cases b409d4032827 and 1054c6189b5a: the scope of the access token is the API level scope, nmbsf-mbs-ud-ingest
 * TS 29.580 V19.6.0 clause A.3: “#When the Nmbsf_MBSUserDataIngestSession API is consumed by a trusted or internal AF, then the”
 * TS 29.580 V19.6.0 clause A.3: “When the Nmbsf_MBSUserDataIngestSession API is consumed by a trusted or internal AF, then”
 */
static bool test_the_scope_of_the_access_token_is_the_ingest_api(unit_test_ctx *ctx)
{
    mbs_af_sc_op_id_t ops[] = {
        MBS_AF_SC_OP_MBSF_UD_INGEST_RETRIEVE_MBS_USER_DATA_ING_SESSIONS,
        MBS_AF_SC_OP_MBSF_UD_INGEST_CREATE_MBS_USER_DATA_ING_SESSION,
        MBS_AF_SC_OP_MBSF_UD_INGEST_MODIFY_IND_MBS_USER_DATA_ING_SESSION,
        MBS_AF_SC_OP_MBSF_UD_INGEST_CREATE_MBS_USER_DATA_ING_STAT_SUBSC,
        MBS_AF_SC_OP_MBSF_UD_INGEST_DELETE_MBS_USER_DATA_ING_STAT_SUBSC,
    };
    size_t i;
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;
    cJSON *body;

    for (i = 0; i < sizeof(ops) / sizeof(*ops); i++) {
        const mbs_af_sc_op_t *op = mbs_af_sc_op_get(ops[i]);

        UT_PTR_NOT_NULL(op);
        UT_STR_EQUAL(op->api_name, "nmbsf-mbs-ud-ingest");
        UT_STR_EQUAL(op->api_version, "v1");
    }
    body = cJSON_Parse(UD_REQ);
    req = mbs_af_sc_request_build(MBS_AF_SC_OP_MBSF_UD_INGEST_CREATE_MBS_USER_DATA_ING_SESSION, AF_API_ROOT, body, emsg, sizeof(emsg));
    cJSON_Delete(body);
    UT_PTR_NOT_NULL(req);
    UT_BOOL_TRUE(mbs_af_sc_request_set_bearer(req, "abc.def"));
    UT_STR_EQUAL(af_test_header(req->http.headers, "Authorization"), "Bearer abc.def");
    ogs_sbi_request_free(req);
    return true;
}

static const unit_test_t nmbsf_mbsuserdataingest_tests[] = {
    { .name = "nmbsf-mbsuserdataingest: create is a post of the ingest session with its distribution sessions [cf8a35258711]",
      .fn = test_create_is_a_post_of_the_ingest_session_with_its_distribution_sessions },
    { .name = "nmbsf-mbsuserdataingest: update is a put or a patch of the ingest session [1036669a3099]",
      .fn = test_update_is_a_put_or_a_patch_of_the_ingest_session },
    { .name = "nmbsf-mbsuserdataingest: a new distribution session has a new key [923e763535e7 bbe70720e611]",
      .fn = test_a_new_distribution_session_has_a_new_key },
    { .name = "nmbsf-mbsuserdataingest: a distribution session is deleted with a null entry [1ea08bcc0a72]",
      .fn = test_a_distribution_session_is_deleted_with_a_null_entry },
    { .name = "nmbsf-mbsuserdataingest: the object acquisition identifiers of a single object session [0c8065ddd841]",
      .fn = test_the_object_acquisition_identifiers_of_a_single_object_session },
    { .name = "nmbsf-mbsuserdataingest: the object acquisition identifiers of the other operating modes [0c8065ddd841]",
      .fn = test_the_object_acquisition_identifiers_of_the_other_operating_modes },
    { .name = "nmbsf-mbsuserdataingest: retrieve and delete address the individual ingest session",
      .fn = test_retrieve_and_delete_address_the_individual_ingest_session },
    { .name = "nmbsf-mbsuserdataingest: the scope of the access token is the API [b409d4032827 1054c6189b5a]",
      .fn = test_the_scope_of_the_access_token_is_the_ingest_api },
};

__attribute__ ((constructor))
static void _init_nmbsf_mbsuserdataingest_tests()
{
    size_t i;

    for (i = 0; i < sizeof(nmbsf_mbsuserdataingest_tests) / sizeof(*nmbsf_mbsuserdataingest_tests); i++) register_unit_test(&nmbsf_mbsuserdataingest_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
