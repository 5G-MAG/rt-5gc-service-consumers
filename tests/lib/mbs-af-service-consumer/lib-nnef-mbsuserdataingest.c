/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF as the consumer of Nnef_MBSUserDataIngestSession of the NEF: the ingest sessions, their status subscriptions
 * and notifications.
 * Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.29.6 and 5.27.
 * Baseline: TS 29.522 V19.7.0
 */
#include <string.h>

#include "af-op-util.h"

#define UD_REQ "{\"mbsUserServId\":\"us1\",\"mbsDisSessInfos\":{\"d1\":{\"distrMethod\":\"PACKET\",\"maxContBitRate\":\"1 Mbps\"}}}"
#define UD_LIST "[" UD_REQ "]"
#define UD_PATCH "{\"mbsDisSessInfos\":{\"d1\":{\"distrMethod\":\"PACKET\",\"maxContBitRate\":\"2 Mbps\"}}}"
#define UDS_REQ "{\"mbsIngSessionId\":\"i1\",\"eventSubscs\":[{\"statusEvent\":\"USER_DATA_ING_SESS_STARTED\"}]," \
                "\"notifUri\":\"https://af.example.com/ud-status\"}"
#define UDS_PATCH "{\"notifUri\":\"https://af.example.com/ud-status2\"}"

static ogs_sbi_request_t *build(mbs_af_sc_op_id_t op, const char *target, const char *body_json, char *emsg)
{
    cJSON *body = body_json ? cJSON_Parse(body_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build(op, target, body, emsg, MBS_AF_SC_ERR_LEN);

    if (body) cJSON_Delete(body);
    return req;
}

/*
 * The creation of an MBS User Data Ingest Session is a POST of the MBSUserDataIngSession on the collection
 * Cases: bd5a4bcb9b5f 18ce0fd40b18 9f54d93bc0d4
 * TS 29.522 V19.7.0 clause 4.4.29.6.2: "This procedure is used by an AF to request the creation of a new MBS User Data Ingest Session at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.6.2: “In order to request the creation of an MBS User Data Ingest Session, including a set of subordinate MBS Distribution Session(s), an AF shall send a Nnef_MBSUserDataIngestSession_Create request message to the NEF using the HTTP POST method and targeting the "MBS User Data Ingest Sessions" collection”
 * TS 29.522 V19.7.0 clause 5.27.2.2.3.2: "This method enables an AF to request the creation of an MBS User Data Ingest Session at the NEF."
 */
static bool test_create_is_a_post_of_the_ingest_session(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_CREATE_MBS_USER_DATA_INGEST_SESSION, "POST", "/sessions", "application/json", UD_REQ, 201, UD_REQ, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_BOOL_TRUE(run_op_case(&c));
    /* the session names its MBS User Service and holds at least one distribution session */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsDisSessInfos\":{\"d1\":{\"distrMethod\":\"PACKET\",\"maxContBitRate\":\"1 Mbps\"}}}", emsg));
    AF_CONTAINS(emsg, "mbsUserServId");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsUserServId\":\"us1\",\"mbsDisSessInfos\":{}}", emsg));
    AF_CONTAINS(emsg, "mbsDisSessInfos");
    /* a distribution session has a method and a maximum bit rate */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsUserServId\":\"us1\",\"mbsDisSessInfos\":{\"d1\":{\"distrMethod\":\"PACKET\"}}}", emsg));
    AF_CONTAINS(emsg, "maxContBitRate");
    return true;
}

/*
 * The retrieval of an MBS User Data Ingest Session is a GET of the Individual MBS User Data Ingest Session
 * Cases: 794b7f933771 84040708cb52 e0de396aedff 6d7c934674a3 2a4255996608 1b7dcb9af3eb
 * TS 29.522 V19.7.0 clause 4.4.29.6.3: "This procedure is used by an AF to request the retrieval of an existing MBS User Data Ingest Session at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.6.3: “In order to request the retrieval of an existing MBS User Data Ingest Session, an AF shall send a Nnef_MBSUserDataIngestSession_Retrieve request message using the HTTP GET method and targeting the URI of the concerned "Individual MBS User Data Ingest Session" resource, as specified in clause 5.27.2”
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.1: “This method allows an AF to retrieve an existing "Individual MBS User Data Ingest Session" resource at the NEF.”
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.1: "This method shall support the URI query parameters specified in table 5.27.2.3.3.1-1."
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.1: "This method shall support the request data structures specified in table 5.27.2.3.3.1-2 and the response data structures and response codes specified in table 5.27.2.3.3.1-3."
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.1: "MBSUserDataIngSession | M | 1 | 200 OK | Successful case. The requested Individual MBS User Data Ingest Session resource is successfully returned."
 */
static bool test_retrieve_is_a_get_of_the_ingest_session(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_RETRIEVE_INDIV_MBS_USER_DATA_INGEST_SESSION, "GET", "/sessions/{sessionId}", NULL, NULL, 200, UD_REQ, 0, false, true};

    return run_op_case(&c);
}

/*
 * The update of an MBS User Data Ingest Session is a PUT of the MBSUserDataIngSession
 * Cases: 1158d084813d 58413a0e01ca 3d61ebee06eb
 * TS 29.522 V19.7.0 clause 4.4.29.6.4: "This procedure is used by an AF to request the update/modification of an existing MBS User Data Ingest Session at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.6.4: “In order to request the update of an existing MBS User Data Ingest Session, an AF shall send a Nnef_MBSUserDataIngestSession_Update request message using the HTTP PUT method and targeting the URI of the corresponding "Individual MBS User Data Ingest Session" resource, with the request body includin”
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.2: “This method enables an AF to request the update of an existing "Individual MBS User Data Ingest Session" resource at the NEF.”
 */
static bool test_update_is_a_put_of_the_ingest_session(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_UPDATE_INDIV_MBS_USER_DATA_INGEST_SESSION, "PUT", "/sessions/{sessionId}", "application/json", UD_REQ, 200, UD_REQ, 204, false, true};

    return run_op_case(&c);
}

/*
 * The modification of an MBS User Data Ingest Session is a PATCH
 * Cases: 1bf4ac842407 0c5fed85ddcb
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.3: “This method enables an AF to request the modification of an existing "Individual MBS User Data Ingest Session" resource at the NEF.”
 * TS 29.522 V19.7.0 clause 4.4.29.6.4: “In order to request the modification of an existing MBS User Data Ingest Session, an AF shall send a Nnef_MBSUserDataIngestSession_Update request message using the HTTP PATCH method and targeting the URI of the corresponding "Individual MBS User Data Ingest Session" resource, with the request body including the MBSUserDataIngSessionPatchEnh data structure, as specified in clause 5.27.2.3.3.3.”
 */
static bool test_modify_is_a_patch_of_the_ingest_session(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_MODIFY_INDIV_MBS_USER_DATA_INGEST_SESSION, "PATCH", "/sessions/{sessionId}", "application/merge-patch+json", UD_PATCH, 200, UD_REQ, 204, false, true};

    return run_op_case(&c);
}

/*
 * The deletion of an MBS User Data Ingest Session is a DELETE of the Individual MBS User Data Ingest Session
 * Cases: a389a10beeb9 d999092dabab 614fbde31e63 923b5c69ad4f 87709c8886a3 da2eadf2e779
 * TS 29.522 V19.7.0 clause 4.4.29.6.5: "This procedure is used by an AF to request the deletion of an existing MBS User Data Ingest Session at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.6.5: “In order to request the deletion of an existing MBS User Data Ingest Session, an AF shall send a Nnef_MBSUserDataIngestSession_Delete request message using the HTTP DELETE method and targeting the URI of the concerned "Individual MBS User Data Ingest Session" resource, as specified in clause 5.27.2”
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.4: “This method enables an AF to request the deletion of an existing "Individual MBS User Data Ingest Session" resource at the NEF.”
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.4: "This method shall support the URI query parameters specified in table 5.27.2.3.3.4-1."
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.4: "This method shall support the request data structures specified in table 5.27.2.3.3.4-2 and the response data structures and response codes specified in table 5.27.2.3.3.4-3."
 * TS 29.522 V19.7.0 clause 5.27.2.3.3.4: "n/a | | | 204 No Content | Successful response. The Individual MBS User Data Ingest Session resource is successfully deleted."
 */
static bool test_delete_is_a_delete_of_the_ingest_session(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_DELETE_INDIV_MBS_USER_DATA_INGEST_SESSION, "DELETE", "/sessions/{sessionId}", NULL, NULL, 204, NULL, 0, false, true};

    return run_op_case(&c);
}

/*
 * The status subscription is a POST of the MBSUserDataIngStatSubsc on the collection
 * Cases: 484798707575 7f570724c866 03450b426376 012448161c4b 1bfc5fee1d17 8bb5be43a680 db2c613de8db 57502ff0ec6d
 * TS 29.522 V19.7.0 clause 4.4.29.6.6: "This procedure is used by an AF to subscribe to MBS User Data Ingest Session status event(s) reporting at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.6.6: “In order to request the creation of an MBS User Data Ingest Session Status Subscription, an AF shall send a Nnef_MBSUserDataIngestSession_StatusSubscribe request message to the NEF using the HTTP POST method and targeting the "MBS User Data Ingest Session Status Subscriptions" collection resource,”
 * TS 29.522 V19.7.0 clause 5.27.2.4.3.2: "This method enables an AF to request the creation of a new MBS User Data Ingest Sesstion Status Subscription at the NEF."
 * TS 29.522 V19.7.0 clause 5.27.2.4.3.2: "This method shall support the URI query parameters specified in table 5.27.2.4.3.2-1."
 * TS 29.522 V19.7.0 clause 5.27.2.4.3.2: "This method shall support the request data structures specified in table 5.27.2.4.3.2-2 and the response data structures and response codes specified in table 5.27.2.4.3.2-3."
 * TS 29.522 V19.7.0 clause 5.27.2.4.3.2: "MBSUserDataIngStatSubsc | M | 1 | Contains the parameters to request the creation of a new MBS User Data Ingest Session Status Subscription at the NEF."
 * TS 29.522 V19.7.0 clause 5.27.2.4.3.2: "MBSUserDataIngStatSubsc | M | 1 | 201 Created | Successful case. A new MBS User Data Ingest Session Status Subscription is successfully created and a representation of the created Individual MBS User Data Ing"
 * TS 29.522 V19.7.0 clause 5.27.2.4.3.2: "Location | string | M | 1 | Contains the URI of the newly created resource, according to the structure: {apiRoot}/3gpp-mbs-ud-ingest/v1/status-subscriptions/{subscriptionId}"
 */
static bool test_status_subscribe_is_a_post_of_the_status_subscription(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_CREATE_MBS_USER_DATA_ING_STAT_SUBSC, "POST", "/status-subscriptions", "application/json", UDS_REQ, 201, UDS_REQ, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_BOOL_TRUE(run_op_case(&c));
    /* the session, the events and the notification URI are named */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"eventSubscs\":[{\"statusEvent\":\"USER_DATA_ING_SESS_STARTED\"}],\"notifUri\":\"https://af.example.com/s\"}", emsg));
    AF_CONTAINS(emsg, "mbsIngSessionId");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsIngSessionId\":\"i1\",\"eventSubscs\":[],\"notifUri\":\"https://af.example.com/s\"}", emsg));
    AF_CONTAINS(emsg, "eventSubscs");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsIngSessionId\":\"i1\",\"eventSubscs\":[{\"statusEvent\":\"USER_DATA_ING_SESS_STARTED\"}]}", emsg));
    AF_CONTAINS(emsg, "notifUri");
    return true;
}

/*
 * The status subscription is retrieved with a GET of the Individual MBS User Data Ingest Session Status Subscription
 * Cases: 1daa004d3405 2180648a1c55 20ccc4a3e181 216e5e084755
 * TS 29.522 V19.7.0 clause 5.27.2.5.3.1: “This method allows an AF to retrieve an existing "Individual MBS User Data Ingest Session Status Subscription" resource at the NEF.”
 * TS 29.522 V19.7.0 clause 5.27.2.5.3.1: "This method shall support the URI query parameters specified in table 5.27.2.5.3.1-1."
 * TS 29.522 V19.7.0 clause 5.27.2.5.3.1: "This method shall support the request data structures specified in table 5.27.2.5.3.1-2 and the response data structures and response codes specified in table 5.27.2.5.3.1-3."
 * TS 29.522 V19.7.0 clause 5.27.2.5.3.1: "MBSUserDataIngStatSubsc | M | 1 | 200 OK | Successful case. The requested Individual MBS User Data Ingest Session Status Subscription resource is successfully returned."
 */
static bool test_status_subscription_is_read_with_a_get(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_RETRIEVE_IND_MBS_USER_DATA_ING_STAT_SUBSC, "GET", "/status-subscriptions/{subscriptionId}", NULL, NULL, 200, UDS_REQ, 0, false, true};

    return run_op_case(&c);
}

/*
 * The status subscription is updated with a PUT
 * Cases: 0299fd26c192 00abc59a9a70
 * TS 29.522 V19.7.0 clause 4.4.29.6.7: "This procedure is used by an AF to request the update/modification of an existing MBS User Data Ingest Session Status Subscription at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.6.7: “In order to request the update of an existing MBS User Data Ingest Session Status Subscription, an AF shall send a Nnef_MBSUserDataIngestSession_StatusSubscribeMod request message using the HTTP PUT method and targeting the URI of the corresponding "Individual MBS User Data Ingest Session Status Su”
 */
static bool test_status_subscription_is_updated_with_a_put(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_UPDATE_IND_MBS_USER_DATA_ING_STAT_SUBSC, "PUT", "/status-subscriptions/{subscriptionId}", "application/json", UDS_REQ, 200, UDS_REQ, 204, false, true};

    return run_op_case(&c);
}

/*
 * The status subscription is modified with a PATCH
 * Cases: 657200a4d478
 * TS 29.522 V19.7.0 clause 4.4.29.6.7: “In order to request the modification of an existing MBS User Data Ingest Session Status Subscription, an AF shall send a Nnef_MBSUserDataIngestSession_StatusSubscribeMod request message using the HTTP PATCH method and targeting the URI of the corresponding "Individual MBS User Data Ingest Session S”
 */
static bool test_status_subscription_is_modified_with_a_patch(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_MODIFY_IND_MBS_USER_DATA_ING_STAT_SUBSC, "PATCH", "/status-subscriptions/{subscriptionId}", "application/merge-patch+json", UDS_PATCH, 200, UDS_REQ, 204, false, true};

    return run_op_case(&c);
}

/*
 * The status subscription is deleted with a DELETE
 * Cases: 0edac95783f7 12c3457cbc08 3851977d89a8 2c73f07e013c 692e5c3d2b82 f4f3cdeb78ca
 * TS 29.522 V19.7.0 clause 4.4.29.6.8: "This procedure is used by an AF to request the deletion of an existing MBS User Data Ingest Session Status Subscription at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.6.8: "In order to request the deletion of an existing MBS User Data Ingest Session Status Subscription, an AF shall send a Nnef_MBSUserDataIngestSession_StatusUnsubscribe request message using the HTTP DELETE method and targeting the URI of the concerned Individual MBS User Data Ingest Session Stats Subs"
 * TS 29.522 V19.7.0 clause 5.27.2.5.3.4: "This method enables an AF to request the deletion of an existing Individual MBS User Data Ingest Session Status Subscription resource at the NEF."
 * TS 29.522 V19.7.0 clause 5.27.2.5.3.4: "This method shall support the URI query parameters specified in table 5.27.2.5.3.4-1."
 * TS 29.522 V19.7.0 clause 5.27.2.5.3.4: "This method shall support the request data structures specified in table 5.27.2.5.3.4-2 and the response data structures and response codes specified in table 5.27.2.5.3.4-3."
 * TS 29.522 V19.7.0 clause 5.27.2.5.3.4: "n/a | | | 204 No Content | Successful response. The Individual MBS User Data Ingest Session Status Subscription resource is successfully deleted."
 */
static bool test_status_unsubscribe_is_a_delete_of_the_status_subscription(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_UD_INGEST_DELETE_IND_MBS_USER_DATA_ING_STAT_SUBSC, "DELETE", "/status-subscriptions/{subscriptionId}", NULL, NULL, 204, NULL, 0, false, true};

    return run_op_case(&c);
}

/*
 * The AF acknowledges a status notification of an ingest session with 204 and refuses an invalid one
 * Cases: 66d244309bd6 560175189acb f8348504d552
 * TS 29.522 V19.7.0 clause 5.27.4.2.3.1: “The MBS User Data Ingest Session Status Change Notification is successfully received.”
 * TS 29.522 V19.7.0 clause 4.4.29.6.9: “Upon successful reception of this notification request, the AF shall acknowledge its successful reception by sending a Nnef_MBSUserDataIngestSession_StatusNotify response message with an HTTP "204 No Content" status code, as specified in clause 5.27.4.2.3.1.”
 * TS 29.522 V19.7.0 clause 4.4.29.6.9: "On failure, the AF shall take proper error handling actions, as specified in clause 5.27.7, and respond to the NEF with an appropriate error status code."
 */
static bool test_status_notification_is_acknowledged_with_204(unit_test_ctx *ctx)
{
    const char *good = "{\"mbsIngSessionId\":\"i1\",\"eventNotifs\":[{\"statusEvent\":\"USER_DATA_ING_SESS_STARTED\","
                       "\"timeStamp\":\"2026-12-22T10:00:00Z\"}]}";
    const char *no_stamp = "{\"mbsIngSessionId\":\"i1\",\"eventNotifs\":[{\"statusEvent\":\"USER_DATA_ING_SESS_STARTED\"}]}";
    const char *bodies[] = {good, no_stamp, "{\"mbsIngSessionId\":\"i1\",\"eventNotifs\":[]}", "{}"};
    const int status[] = {204, 400, 400, 400};
    int i;

    for (i = 0; i < 4; i++) {
        cJSON *body = NULL;
        ogs_sbi_request_t *req = af_test_notification("POST", "application/json", bodies[i]);
        ogs_sbi_response_t *rsp = mbs_af_sc_notification_receive(MBS_AF_SC_CB_UD_INGEST_MBS_USER_DATA_INGEST_SESSION_STATUS_NOTIF, req, &body);

        UT_PTR_NOT_NULL(rsp);
        UT_INT_EQUAL(rsp->status, status[i]);
        if (body) cJSON_Delete(body);
        ogs_sbi_response_free(rsp);
        ogs_sbi_request_free(req);
    }
    return true;
}

static const unit_test_t nnef_mbsuserdataingest_tests[] = {
    { .name = "nnef-mbsuserdataingest: create is a post of the ingest session [bd5a4bcb9b5f 18ce0fd40b18]",
      .fn = test_create_is_a_post_of_the_ingest_session },
    { .name = "nnef-mbsuserdataingest: retrieve is a get of the ingest session [794b7f933771 84040708cb52]",
      .fn = test_retrieve_is_a_get_of_the_ingest_session },
    { .name = "nnef-mbsuserdataingest: update is a put of the ingest session [1158d084813d 58413a0e01ca]",
      .fn = test_update_is_a_put_of_the_ingest_session },
    { .name = "nnef-mbsuserdataingest: modify is a patch of the ingest session [1bf4ac842407 0c5fed85ddcb]",
      .fn = test_modify_is_a_patch_of_the_ingest_session },
    { .name = "nnef-mbsuserdataingest: delete is a delete of the ingest session [a389a10beeb9 d999092dabab]",
      .fn = test_delete_is_a_delete_of_the_ingest_session },
    { .name = "nnef-mbsuserdataingest: status subscribe is a post of the status subscription [484798707575 7f570724c866]",
      .fn = test_status_subscribe_is_a_post_of_the_status_subscription },
    { .name = "nnef-mbsuserdataingest: status subscription is read with a get [1daa004d3405 2180648a1c55]",
      .fn = test_status_subscription_is_read_with_a_get },
    { .name = "nnef-mbsuserdataingest: status subscription is updated with a put [0299fd26c192 00abc59a9a70]",
      .fn = test_status_subscription_is_updated_with_a_put },
    { .name = "nnef-mbsuserdataingest: status subscription is modified with a patch [657200a4d478]",
      .fn = test_status_subscription_is_modified_with_a_patch },
    { .name = "nnef-mbsuserdataingest: status unsubscribe is a delete of the status subscription [0edac95783f7 12c3457cbc08]",
      .fn = test_status_unsubscribe_is_a_delete_of_the_status_subscription },
    { .name = "nnef-mbsuserdataingest: the status notification is acknowledged with 204 [66d244309bd6 560175189acb f8348504d552]",
      .fn = test_status_notification_is_acknowledged_with_204 },
};

__attribute__ ((constructor))
static void _init_nnef_mbsuserdataingest_tests()
{
    size_t i;

    for (i = 0; i < sizeof(nnef_mbsuserdataingest_tests) / sizeof(*nnef_mbsuserdataingest_tests); i++) register_unit_test(&nnef_mbsuserdataingest_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
