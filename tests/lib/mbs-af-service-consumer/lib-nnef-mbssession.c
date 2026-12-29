/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF as the consumer of Nnef_MBSSession of the NEF: the MBS sessions, their status subscriptions and notifications,
 * and the MBS parameters provisioning.
 * Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.29.3, 4.4.29.4 and 5.20.
 * Baseline: TS 29.522 V19.7.0
 */
#include <string.h>

#include "af-op-util.h"

#define SESS_REQ "{\"afId\":\"af1\",\"mbsSession\":{\"mbsSessionId\":{\"tmgi\":" TMGI "},\"serviceType\":\"MULTICAST\"}}"
#define SESS_RSP "{\"mbsSession\":{\"mbsSessionId\":{\"tmgi\":" TMGI "},\"serviceType\":\"MULTICAST\"}}"
#define SESS_PATCH "[{\"op\":\"replace\",\"path\":\"/activityStatus\",\"value\":\"ACTIVE\"}]"
#define SUBSC_REQ "{\"afId\":\"af1\",\"subscription\":{\"mbsSessionId\":{\"tmgi\":" TMGI "},\"eventList\":[{\"eventType\":\"MBS_REL_TMGI_EXPIRY\"}]," \
                  "\"notifyUri\":\"https://af.example.com/mbs-status\"}}"
#define SUBSC_RSP "{\"afId\":\"af1\",\"subscription\":{\"mbsSessionId\":{\"tmgi\":" TMGI "},\"eventList\":[{\"eventType\":\"MBS_REL_TMGI_EXPIRY\"}]," \
                  "\"notifyUri\":\"https://af.example.com/mbs-status\"},\"subscriptionId\":\"sub1\"}"
#define PP_AUTH "{\"extGroupId\":\"extgid-g1@example.com\",\"mbsSessionIdList\":{\"5mbsSessionIds\":[{\"tmgi\":" TMGI "}]}}"
#define PP_REQ "{\"afId\":\"af1\",\"mbsSessAuthData\":" PP_AUTH "}"
#define PP_PATCH "{\"mbsSessAuthData\":" PP_AUTH "}"
#define NEW_SESSION_URI AF_API_ROOT "/3gpp-mbs-session/v1/mbs-sessions/s1"

static ogs_sbi_request_t *build(mbs_af_sc_op_id_t op, const char *target, const char *body_json, char *emsg)
{
    cJSON *body = body_json ? cJSON_Parse(body_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build(op, target, body, emsg, MBS_AF_SC_ERR_LEN);

    if (body) cJSON_Delete(body);
    return req;
}

/*
 * The creation of an MBS session is a POST on the MBS Sessions collection, with the AF and the session
 * Cases: c93e16e16f7d 9d2ca84c1cbb 782af722e2d0 529c4ee7b1b5 875fd09fd094 afcd829094ea d33d89e2be3e
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “This procedure is used by an AF to request the creation of a multicast or a broadcast MBS session or, for a location dependent MBS session, the part of an MBS Session within an MBS service area.”
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “In order to request the creation of an MBS Session, an AF shall send a Nnef_MBSSession_Create request to the NEF using the HTTP POST method and targeting the "MBS Sessions" collection resource with the request message body including the MbsSessionCreateReq data structure that shall contain:”
 * TS 29.522 V19.7.0 clause 5.20.2.2.3.1: "This method enables an AF to request the creation of an MBS session resource at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.3.1: "The procedures described in the clauses below are used by an AF to create, update or delete MBS session(s) and to subscribe to / unsubscribe from MBS Session Status event(s) reporting at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.1: "The procedures described in the clauses below are used by an AF to interact with the 5GC for MBS management as defined in 3GPP TS 23.247 [53] and 3GPP TS 26.502 [65], in order to carry out the following procedures:"
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- within the "afId" attribute, the identifier of the AF that is sending the request; and”
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- within the "mbsSession" attribute, the characteristics of the MBS session that is to be created.”
 */
static bool test_create_is_a_post_of_the_create_request_on_the_sessions_collection(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, "POST", "/mbs-sessions", "application/json", SESS_REQ, 201, SESS_RSP, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_BOOL_TRUE(run_op_case(&c));
    /* both attributes are mandatory */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsSession\":{\"mbsSessionId\":{\"tmgi\":" TMGI "},\"serviceType\":\"MULTICAST\"}}", emsg));
    AF_CONTAINS(emsg, "afId");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"afId\":\"af1\"}", emsg));
    AF_CONTAINS(emsg, "mbsSession");
    /* the session has a service type and an identifier or a request for a TMGI */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true}}", emsg));
    AF_CONTAINS(emsg, "serviceType");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"afId\":\"af1\",\"mbsSession\":{\"serviceType\":\"BROADCAST\"}}", emsg));
    AF_CONTAINS(emsg, "mbsSession");
    return true;
}

/*
 * What an MBS session creation carries follows from the type of the session
 * Cases: c8ac258382a8 1c40e1a2750b
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- within the "tmgiAllocReq" attribute, the TMGI allocation request indication, if the "mbsSessionId" attribute is either absent or does not contain a TMGI; and”
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- within the "activityStatus" attribute, the MBS session activity status (i.e. active or inactive); and”
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- within the " mbsFsaIdList" attribute, the list of MBS frequency selection area Identifiers (i.e. FSA IDs); and”
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- when the "5MBS2" feature is supported:”
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- within the "nrRedCapUeInfo" attribute, the NR RedCap UE Information.”
 * TS 23.247 V19.3.0 clause 7.1.1.2: “For broadcast communication, the AF may include the information that the broadcast MBS session is intended for NR (e)RedCap UEs only, or UEs that are neither NR RedCap UEs nor NR eRedCap UEs, or any kind of UEs in the "NR RedCap UE Information" parameter (as defined in clause 6.19).”
 * TS 23.247 V19.3.0 clause 6.1.2: “For a Multicast MBS session, it is required that the 5GC authorizes the UE based on the MBS subscription data and whether the Multicast MBS session is "open to any UEs", which are preconfigured, or provided by the AF (see clause 7.2.9).”
 */
static bool test_create_follows_the_rules_of_the_session_attributes(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    /* a TMGI is asked for when the identifier of the session has none */
    req = build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"MULTICAST\"}}", emsg);
    UT_PTR_NOT_NULL(req);
    ogs_sbi_request_free(req);
    UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"mbsSessionId\":{\"tmgi\":" TMGI "},"
        "\"serviceType\":\"MULTICAST\"}}", emsg));
    AF_CONTAINS(emsg, "tmgiAllocReq");

    /* the activity status is of a multicast session, the FSA list of a broadcast one */
    req = build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"MULTICAST\",\"activityStatus\":\"ACTIVE\","
        "\"anyUeInd\":true}}", emsg);
    UT_PTR_NOT_NULL(req);
    ogs_sbi_request_free(req);
    UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"BROADCAST\",\"activityStatus\":\"ACTIVE\"}}",
        emsg));
    AF_CONTAINS(emsg, "multicast");
    req = build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"BROADCAST\",\"mbsFsaIdList\":[\"000001\"]}}",
        emsg);
    UT_PTR_NOT_NULL(req);
    ogs_sbi_request_free(req);
    UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"MULTICAST\",\"mbsFsaIdList\":[\"000001\"]}}",
        emsg));
    AF_CONTAINS(emsg, "broadcast");

    /* the associated session and the RedCap information of a broadcast session need the 5MBS2 feature */
    UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"BROADCAST\","
        "\"nrRedCapUeInfo\":\"NR_REDCAP_UE_ONLY\"}}", emsg));
    AF_CONTAINS(emsg, "5MBS2");
    req = build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"suppFeat\":\"1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"BROADCAST\","
        "\"nrRedCapUeInfo\":\"NR_REDCAP_UE_ONLY\"}}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"nrRedCapUeInfo\":\"NR_REDCAP_UE_ONLY\"");
    ogs_sbi_request_free(req);

    /* what the NEF sets is not sent: the TMGI and the area session ID are read-only */
    UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"MULTICAST\",\"tmgi\":" TMGI "}}", emsg));
    AF_CONTAINS(emsg, "read-only");
    return true;
}

/*
 * The Associated Session ID of a broadcast MBS session is given in the creation only where the feature 5MBS2 is supported
 * Cases: 53f2b4ff6a66
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- when the "5MBS2" feature is supported:”
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- within the "associatedSessionId" attribute, the Associated Session ID; and”
 */
static bool test_associated_session_id_needs_the_5mbs2_feature(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"BROADCAST\","
        "\"associatedSessionId\":\"mocn-session-1\"}}", emsg));
    AF_CONTAINS(emsg, "5MBS2");
    req = build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"suppFeat\":\"1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"BROADCAST\","
        "\"associatedSessionId\":\"mocn-session-1\"}}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"associatedSessionId\":\"mocn-session-1\"");
    ogs_sbi_request_free(req);
    /* an identifier given as an SSM is one as well */
    req = build(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, AF_API_ROOT,
        "{\"afId\":\"af1\",\"suppFeat\":\"1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"serviceType\":\"BROADCAST\","
        "\"associatedSessionId\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.1.2.3\"},\"destIpAddr\":{\"ipv4Addr\":\"232.9.8.7\"}}}}", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"associatedSessionId\":{");
    ogs_sbi_request_free(req);
    return true;
}

/*
 * The response to a creation holds the TMGI, the area session ID and the ingress address that were asked for
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- the allocated TMGI for the MBS session, if the MBS session creation request included a "tmgiAllocReq" attribute requesting TMGI allocation for the MBS session, within the "tmgi" attribute;”
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “- the area session ID assigned by the MB-SMF in the case of a location dependent MBS within the "areaSessionId" attribute;”
 */
static bool test_create_response_has_what_the_request_asked_for(unit_test_ctx *ctx)
{
    cJSON *rq = cJSON_Parse("{\"afId\":\"af1\",\"suppFeat\":\"1\",\"mbsSession\":{\"tmgiAllocReq\":true,\"locationDependent\":true,"
                            "\"serviceType\":\"MULTICAST\",\"ingressTunAddrReq\":true}}");
    const char *full = "{\"suppFeat\":\"1\",\"mbsSession\":{\"tmgi\":" TMGI ",\"expirationTime\":\"2026-12-22T10:00:00Z\","
                       "\"areaSessionId\":7,\"ingressTunAddr\":[{\"ipv4Addr\":\"10.0.0.9\",\"portNumber\":5000}]}}";
    ogs_sbi_response_t *rsp = af_test_response(201, "application/json", NEW_SESSION_URI, full);
    mbs_af_sc_result_t *res = mbs_af_sc_response_handle(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, rq, rsp);

    UT_PTR_NOT_NULL(res);
    if (!res->success) fprintf(stderr, "%s\n", res->error);
    UT_BOOL_TRUE(res->success);
    UT_STR_EQUAL(res->resource_id, "s1");
    mbs_af_sc_result_free(res);
    ogs_sbi_response_free(rsp);

    /* each of them is missing in turn */
    {
        const char *without[] = {"\"tmgi\":" TMGI ",", "\"areaSessionId\":7,", "\"ingressTunAddr\":[{\"ipv4Addr\":\"10.0.0.9\",\"portNumber\":5000}]",
                                 "\"expirationTime\":\"2026-12-22T10:00:00Z\","};
        const char *names[] = {"tmgi", "areaSessionId", "ingressTunAddr", "expirationTime"};
        int i;

        for (i = 0; i < 4; i++) {
            char text[1024], *at;

            snprintf(text, sizeof(text), "%s", full);
            at = strstr(text, without[i]);
            UT_PTR_NOT_NULL(at);
            memmove(at, at + strlen(without[i]), strlen(at + strlen(without[i])) + 1);
            /* the object may now end in a comma */
            while ((at = strstr(text, ",}")) != NULL) memmove(at, at + 1, strlen(at));
            rsp = af_test_response(201, "application/json", NEW_SESSION_URI, text);
            res = mbs_af_sc_response_handle(MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION, rq, rsp);
            UT_PTR_NOT_NULL(res);
            UT_BOOL_FALSE(res->success);
            AF_CONTAINS(res->error, names[i]);
            mbs_af_sc_result_free(res);
            ogs_sbi_response_free(rsp);
        }
    }
    cJSON_Delete(rq);
    return true;
}

/*
 * The modification of an MBS session is a PATCH of the Individual MBS Session with patch items
 * Cases: 56a44cea9397 fe53d865b0b7 e38722f39e5e
 * TS 29.522 V19.7.0 clause 4.4.29.3.3: “This procedure is used by an AF to request the modification of an existing multicast or a broadcast MBS session or, for a location dependent MBS session, the part of an MBS Session within an MBS service area.”
 * TS 29.522 V19.7.0 clause 4.4.29.3.3: “In order to request the modification of an existing MBS Session, an AF shall send a Nnef_MBSSession_Update request using the HTTP PATCH method and targeting the URI of the corresponding "Individual MBS Session" resource and the request message body including an array of PatchItem data structure(s)”
 * TS 29.522 V19.7.0 clause 5.20.2.3.3.1: "The HTTP PATCH method enables an AF to request the modification of an existing Individual MBS Session resource at the NEF."
 */
static bool test_update_is_a_patch_of_the_individual_session_resource(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_MODIFY_IND_MBS_SESSION, "PATCH", "/mbs-sessions/{mbsSessionRef}", "application/json-patch+json", SESS_PATCH, 200, "{\"reducedMbsServArea\":" TAI_AREA "}", 204, false, true};

    return run_op_case(&c);
}

/*
 * Only some attributes of an MBS session are modified
 * Cases: a869e35f6333 9adf5412176c
 * TS 29.522 V19.7.0 clause 4.4.29.3.3: “For a multicast or a broadcast MBS session, only the "mbsServiceArea" attribute, and/or the "mbsServInfo" attribute may be modified.”
 * TS 29.522 V19.7.0 clause 4.4.29.3.3: “For a multicast MBS session, the "activityStatus" attribute may also be modified.”
 * TS 29.522 V19.7.0 clause 4.4.29.3.3: “For a broadcast MBS session, the "mbsFsaIdList" attribute may also be modified.”
 * TS 23.247 V19.3.0 clause 7.1.1.6: "1. AF of content provider initiates MBS Session Update to a NEF/MBSF, e.g. to update MBS service area and/or update MBS Service Information (as defined in clause 6.14), or to activate or deactivate an MBS session. AF may provide updated information for an MBS session (identified by MBS session ID) by sending an Nnef_MBSSession_Update Request (MBS Session ID, [MBS Service Information], [MBS service area], [MBS session state (active/inactive)], [NR RedCap UE Information])."
 * TS 23.247 V19.3.0 clause 7.3.3: "1. The AF starts MBS session update procedure by sending Nnef_MBSSession_Update Request to the NEF/MBSF with TMGI (steps 1-6 and steps 9-10 in Figure 7.1.1.6-1, or steps 1-12 and steps 15-16 in Figure 7.1.1.7-1). The AF may adjust service requirement and/or broadcast area. The service requirements adjustment may lead to addition of new MBS QoS Flow(s), removal of existing MBS QoS Flow(s) or update of existing MBS QoS Flow(s)."
 */
static bool test_only_the_modifiable_attributes_of_a_session_are_patched(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;
    const char *ok[] = {"/mbsServiceArea", "/mbsServInfo", "/activityStatus", "/mbsFsaIdList", "/mbsServiceArea/taiList/0"};
    const char *refused[] = {"/serviceType", "/mbsSessionId", "/dnn", "/terminationTime", "/anyUeInd", "/mbsServiceAreaX"};
    char patch[256];
    int i;

    for (i = 0; i < 5; i++) {
        snprintf(patch, sizeof(patch), "[{\"op\":\"remove\",\"path\":\"%s\"}]", ok[i]);
        req = build(MBS_AF_SC_OP_SESSION_MODIFY_IND_MBS_SESSION, NEW_SESSION_URI, patch, emsg);
        UT_PTR_NOT_NULL(req);
        ogs_sbi_request_free(req);
    }
    for (i = 0; i < 6; i++) {
        snprintf(patch, sizeof(patch), "[{\"op\":\"replace\",\"path\":\"%s\",\"value\":1}]", refused[i]);
        UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_MODIFY_IND_MBS_SESSION, NEW_SESSION_URI, patch, emsg));
        AF_CONTAINS(emsg, "can be modified");
    }
    /* a patch holds at least one item */
    UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_MODIFY_IND_MBS_SESSION, NEW_SESSION_URI, "[]", emsg));
    return true;
}

/*
 * The deletion of an MBS session is a DELETE of the Individual MBS Session
 * Cases: 2568a0b06722 6ba5cd3b88db 5a7e53591712
 * TS 29.522 V19.7.0 clause 4.4.29.3.4: “This procedure is used by an AF to request the deletion of an existing multicast or a broadcast MBS session or, for a location dependent MBS session, the part of an MBS Session within an MBS service area.”
 * TS 29.522 V19.7.0 clause 4.4.29.3.4: “In order to request the deletion of an existing MBS Session, an AF shall send a Nnef_MBSSession_Delete request using the HTTP DELETE method and targeting the URI of the corresponding "Individual MBS Session" resource.”
 * TS 29.522 V19.7.0 clause 5.20.2.3.3.3: "This method enables an AF to request the deletion of an Individual MBS Session resource at the NEF."
 */
static bool test_delete_is_a_delete_of_the_individual_session_resource(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_DELETE_IND_MBS_SESSION, "DELETE", "/mbs-sessions/{mbsSessionRef}", NULL, NULL, 204, NULL, 0, false, true};

    return run_op_case(&c);
}

/*
 * The status subscription is a POST of an MbsSessionSubsc on the MBS Session Subscriptions collection
 * Cases: 696124716b95 5f35e83581d9 53cd1781abe1
 * TS 29.522 V19.7.0 clause 4.4.29.3.5: "This procedure is used by an AF to request to create a subscription to MBS session status event(s) reportingfor a multicast or a broadcast MBS session or, for a location dependent MBS session, the part of an MBS Session within an MBS service area."
 * TS 29.522 V19.7.0 clause 4.4.29.3.5: “In order to request the creation of a new subscription to MBS Session status event(s) reporting, an AF shall send a Nnef_MBSSession_StatusSubscribe request to the NEF using the HTTP POST method and targeting the "MBS Session Subscriptions" collection resource, with the request body including the Mb”
 * TS 29.522 V19.7.0 clause 5.20.2.4.3.2: "This method enables an AF to request the creation of an MBS Session Subscription resource at the NEF."
 * TS 29.571 V19.8.0 clause 5.9.4.7: "Identifier of the MBS Session for which the subscription is created. This IE shall be present, except for an MBS session subscription request that is sent within an MBS session creation request."
 */
static bool test_status_subscribe_is_a_post_on_the_subscriptions_collection(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSIONS_SUBSC, "POST", "/mbs-sessions/subscriptions", "application/json", SUBSC_REQ, 201, SUBSC_RSP, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_BOOL_TRUE(run_op_case(&c));
    /* a subscription of its own names the MBS session */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"afId\":\"af1\",\"subscription\":{\"eventList\":[{\"eventType\":\"MBS_REL_TMGI_EXPIRY\"}],"
                                          "\"notifyUri\":\"https://af.example.com/mbs-status\"}}", emsg));
    AF_CONTAINS(emsg, "mbsSessionId");
    /* the events and the notification URI are mandatory */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"afId\":\"af1\",\"subscription\":{\"mbsSessionId\":{\"tmgi\":" TMGI "}}}", emsg));
    return true;
}

/*
 * The URI of the subscription that was created with the session is built from the URI of the session
 * Cases: c64ac13a847c
 * TS 29.522 V19.7.0 clause 4.4.29.3.2: “The AF shall construct the URI of the created "Individual MBS Session Subscription" resource by appending the path segments "/subscriptions/{subscriptionId}", where the "subscriptionId" takes the value of the received "subscriptionId" attribute, to the URI of the created "Individual MBS Session" re”
 */
static bool test_session_subscription_uri_is_built_from_the_session_uri(unit_test_ctx *ctx)
{
    char *uri = mbs_af_sc_session_subscription_uri(NEW_SESSION_URI, "sub1");

    UT_STR_EQUAL(uri, NEW_SESSION_URI "/subscriptions/sub1");
    ogs_free(uri);
    /* a slash at the end of the URI of the session does not double */
    uri = mbs_af_sc_session_subscription_uri(NEW_SESSION_URI "/", "sub1");
    UT_STR_EQUAL(uri, NEW_SESSION_URI "/subscriptions/sub1");
    ogs_free(uri);
    UT_PTR_NULL(mbs_af_sc_session_subscription_uri(NEW_SESSION_URI, ""));
    UT_PTR_NULL(mbs_af_sc_session_subscription_uri(NULL, "sub1"));
    return true;
}

/*
 * The Individual MBS Session Subscription is retrieved with a GET
 * Cases: 8ded97736bbf 044846dba5de 851d535f68fc 4508e77b75a2
 * TS 29.522 V19.7.0 clause 5.20.2.5.3.1: "This method enables an AF to request to retrieve an existing Individual MBS Session Subscription resource at the NEF."
 * TS 29.522 V19.7.0 clause 5.20.2.5.3.1: "This method shall support the URI query parameters specified in table 5.20.2.5.3.1-1."
 * TS 29.522 V19.7.0 clause 5.20.2.5.3.1: "This method shall support the request data structures specified in table 5.20.2.5.3.1-2 and the response data structures and response codes specified in table 5.20.2.5.3.1-3."
 * TS 29.522 V19.7.0 clause 5.20.2.5.3.1: "MbsSessionSubsc | M | 1 | 200 OK | Successful case. The requested Individual MBS Session Subscription resource is returned."
 */
static bool test_status_subscription_is_read_with_a_get_of_its_resource(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_READ_IND_MBS_SESSIONS_SUBSC, "GET", "/mbs-sessions/subscriptions/{subscriptionId}", NULL, NULL, 200, SUBSC_RSP, 0, false, true};

    return run_op_case(&c);
}

/*
 * The status subscription is deleted with a DELETE of the Individual MBS Session Subscription
 * Cases: 997a383e6152 21d6ebc7a4fd 3ec75d59690a 3d59da4b92ad 038c28eab17d 15af7f03cbd1 c42a1404fe2f
 * TS 29.522 V19.7.0 clause 4.4.29.3.6: "This procedure is used by an AF to request the deletion of an existing subscription to MBS session status event(s) reportingfor a multicast or a broadcast MBS session or, for a location dependent MBS session, the part of an MBS Session within an MBS service area."
 * TS 29.522 V19.7.0 clause 4.4.29.3.6: “In order to request the deletion of an existing subscription to MBS Session status event(s) reporting, an AF shall send a Nnef_MBSSession_StatusUnsubscribe request to the NEF using the HTTP DELETE method and targeting the corresponding "Individual MBS Session Subscription" resource.”
 * TS 29.522 V19.7.0 clause 5.20.2.5.3.2: "This method enables an AF to request the deletion of an existing Individual MBS Session Subscription resource at the NEF."
 * TS 29.522 V19.7.0 clause 5.20.2.5.3.2: "This method shall support the URI query parameters specified in table 5.20.2.5.3.2-1."
 * TS 29.522 V19.7.0 clause 5.20.2.5.3.2: "This method shall support the request data structures specified in table 5.20.2.5.3.2-2 and the response data structures and response codes specified in table 5.20.2.5.3.2-3."
 * TS 29.522 V19.7.0 clause 5.20.2.5.3.2: "NOTE: The mandatory HTTP error status code for the DELETE method listed in table 5.2.6-1 of 3GPP TS 29.122 [4] also apply."
 * TS 29.522 V19.7.0 clause 5.20.2.5.3.2: "n/a | | | 204 No Content | Successful case. The concerned Individual MBS Session Subscription resource is successfully deleted."
 */
static bool test_status_unsubscribe_is_a_delete_of_the_subscription(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_DELETE_IND_MBS_SESSIONS_SUBSC, "DELETE", "/mbs-sessions/subscriptions/{subscriptionId}", NULL, NULL, 204, NULL, 0, false, true};

    return run_op_case(&c);
}

/*
 * The AF acknowledges a status notification with 204 and refuses an incomplete event report
 * Cases: 1ab18304bcdd 0ea72f6d75ba 0fa645db8968
 * TS 29.522 V19.7.0 clause 5.20.4.2.3.1: “The MBS Session Status notification is successfully received.”
 * TS 29.522 V19.7.0 clause 4.4.29.3.7: “Upon reception of this notification request, the AF shall acknowledge its successful reception by sending a Nnef_MBSSession_StatusNotify response with an HTTP "204 No Content" status code.”
 * TS 29.522 V19.7.0 clause 4.4.29.3.7: "On failure, the AF shall take proper error handling actions, as specified in clause 5.20.7, and respond to the NEF with an appropriate error status code."
 * TS 29.571 V19.8.0 clause 5.9.4.10: “ingressTunAddrInfo | IngressTunAddrInfo | C | 0..1 | This IE shall be present if the eventType IE indicates "INGRESS_TUNNEL_ADD_CHANGE".”
 * TS 29.571 V19.8.0 clause 5.9.4.10: “broadcastDelStatus | BroadcastDeliveryStatus | C | 0..1 | This IE shall be present if the eventType IE indicates "BROADCAST_DELIVERY_STATUS".”
 */
static bool test_status_notification_is_acknowledged_with_204(unit_test_ctx *ctx)
{
    const char *good = "{\"eventList\":{\"eventReportList\":[{\"eventType\":\"BROADCAST_DELIVERY_STATUS\","
                       "\"timeStamp\":\"2026-12-22T10:00:00Z\",\"broadcastDelStatus\":\"STARTED\"}]}}";
    const char *no_status = "{\"eventList\":{\"eventReportList\":[{\"eventType\":\"BROADCAST_DELIVERY_STATUS\"}]}}";
    const char *no_tunnel = "{\"eventList\":{\"eventReportList\":[{\"eventType\":\"INGRESS_TUNNEL_ADD_CHANGE\"}]}}";
    const char *expiry = "{\"eventList\":{\"eventReportList\":[{\"eventType\":\"MBS_REL_TMGI_EXPIRY\"}]}}";
    const char *bodies[] = {good, no_status, no_tunnel, expiry, "{}", "{not json"};
    const int status[] = {204, 400, 400, 204, 400, 400};
    int i;

    for (i = 0; i < 6; i++) {
        cJSON *body = NULL;
        ogs_sbi_request_t *req = af_test_notification("POST", "application/json", bodies[i]);
        ogs_sbi_response_t *rsp = mbs_af_sc_notification_receive(MBS_AF_SC_CB_SESSION_MBS_SESSION_STATUS_NOTIFICATION, req, &body);

        UT_PTR_NOT_NULL(rsp);
        UT_INT_EQUAL(rsp->status, status[i]);
        if (status[i] == 204) {
            UT_PTR_NOT_NULL(body);
            cJSON_Delete(body);
        } else {
            UT_PTR_NULL(body);
        }
        ogs_sbi_response_free(rsp);
        ogs_sbi_request_free(req);
    }
    return true;
}

/*
 * The provisioning of MBS session authorization information is a POST of an MbsPpData on the MBS Parameters Provisionings collection
 * Cases: 257ebf957a94 c2b930c78771 2d7eaec2b456 35edbe4450cc ef9a517d1e1e 694cbe4e533e a359b74c6dd9 ef1fd9931f21 7d697d3e8fcc 18d1d6cd8c5f ddaa31146e77 f5243a0a8db2 83019679c33a e0509e129a66 07932f11ac75 c6fcbd36f8d2 f845d7cdd386
 * TS 29.522 V19.7.0 clause 5.20.2.6.3.2: "This method enables an AF to request the creation of a new MBS Parameters Provisioning at the NEF."
 * TS 29.522 V19.7.0 clause 5.20.2.6.3.2: "This method shall support the URI query parameters specified in table 5.20.2.6.3.2-1."
 * TS 29.522 V19.7.0 clause 5.20.2.6.3.2: "This method shall support the request data structures specified in table 5.20.2.6.3.2-2 and the response data structures and response codes specified in table 5.20.2.6.3.2-3."
 * TS 29.522 V19.7.0 clause 5.20.2.6.3.2: “MbsPpData | M | 1 | 201 Created | Successful case. A representation of the created Individual MBS Parameters Provisioning resource is returned. The URI of the created resource shall be returned in an HTTP "Location" header”
 * TS 29.522 V19.7.0 clause 5.20.2.6.3.2: "Location | string | M | 1 | Contains the URI of the newly created resource, according to the structure: {apiRoot}/3gpp-mbs-session/v1/mbs-pp/{mbsPpId}"
 * TS 29.522 V19.7.0 clause 5.20.2.6.3.2: "MbsPpData | M | 1 | Contain the representation of the new MBS Parameters Provisioning to be created at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: "This procedure is used by an AF to request the creation/update/deletion of an MBS Session Authorization information provisioning for a multicast MBS group."
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “In order to request the creation of an MBS Parameters Provisioning for the purpose of MBS Session Authorization information provisioning for a multicast MBS group, an AF shall trigger the Nnef_MBSSession API by sending an HTTP POST request to the NEF targeting the "MBS Parameters Provisionings" col”
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “- within the "afId" attribute, the identifier of the AF that is sending the request;”
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “- within the "mbsSessAuthData" attribute, the MBS Session Authorization information data to be provisioned, encoded via the MbsSessAuthData data structure that shall contain:”
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “- within the "extGroupId" attribute, the external group identifier of the targeted multicast MBS Group; and”
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “- within the "gpsisList" attribute, the list of the GPSI(s) of the member UE(s) constituting the multicast MBS group, if the multicast MBS group has not yet been created or the list of its member(s) needs to be updated; and”
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “- within the "mbsSessionIdList" attribute, the identifier(s) of the multicast MBS Session(s) that the multicast MBS group is authorized to join;”
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “- within the "suppFeat" attribute, the features supported by the AF, if applicable (i.e. feature negociation needs to take place).”
 * TS 23.247 V19.3.0 clause 7.2.9: "- The AF may provision the MBS Session Authorization information to the 5GC. The MBS Session Authorization information is associated with a group of UEs."
 * TS 23.247 V19.3.0 clause 7.2.9: "- The AF may support multicast MBS group membership management and provide parameters as described in Table 7.2.9-2."
 */
static bool test_parameters_provisioning_is_a_post_on_the_mbs_pp_collection(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_CREATE_MBS_PARAMS_PROVISIONING, "POST", "/mbs-pp", "application/json", PP_REQ, 201, PP_REQ, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    UT_BOOL_TRUE(run_op_case(&c));
    /* the AF, the external group and the sessions are named, the members and the features are optional */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"mbsSessAuthData\":" PP_AUTH "}", emsg));
    AF_CONTAINS(emsg, "afId");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"afId\":\"af1\",\"mbsSessAuthData\":{\"mbsSessionIdList\":{\"5mbsSessionIds\":[{\"tmgi\":" TMGI "}]}}}", emsg));
    AF_CONTAINS(emsg, "extGroupId");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"afId\":\"af1\",\"mbsSessAuthData\":{\"extGroupId\":\"extgid-g1@example.com\"}}", emsg));
    AF_CONTAINS(emsg, "mbsSessionIdList");
    req = build(c.op, AF_API_ROOT, "{\"afId\":\"af1\",\"suppFeat\":\"1\",\"mbsSessAuthData\":{\"extGroupId\":\"extgid-g1@example.com\","
                                  "\"gpsisList\":{\"u1\":\"msisdn-41791234567\"},\"mbsSessionIdList\":{\"5mbsSessionIds\":[{\"tmgi\":" TMGI "}]}}}", emsg);
    if (!req) fprintf(stderr, "%s\n", emsg);
    UT_PTR_NOT_NULL(req);
    AF_CONTAINS(req->http.content, "\"gpsisList\"");
    ogs_sbi_request_free(req);
    /* a provisioning without authorization data and without assistance information provisions nothing */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"afId\":\"af1\"}", emsg));
    AF_CONTAINS(emsg, "mbsSessAuthData or mbsSessAssistInfo");
    return true;
}

/*
 * The provisioning of MBS session assistance information announces the 5MBS2 feature
 * Cases: 7a86cfb87447 5aad0c223693 f8ab904bea75 5153f1673b53 b6ba19f18dbb bc38deb727ce 276171f495a4 b8f83efc7b56
 * TS 29.522 V19.7.0 clause 4.4.29.4.3: “When the "5MBS2" feature is supported, this procedure is used by an AF to request the creation/update/deletion of an MBS Session Assistance information provisioning for multicast MBS sessions.”
 * TS 29.522 V19.7.0 clause 4.4.29.4.3: “In order to request the creation of an MBS Parameters Provisioning for the purpose of MBS Session Assistance information provisioning for multicast MBS sessions, an AF shall trigger the Nnef_MBSSession API by sending an HTTP POST request to the NEF targeting the "MBS Parameters Provisionings" colle”
 * TS 29.522 V19.7.0 clause 4.4.29.4.1: "The procedures described in the clauses below are used by an AF to perform MBS parameters provisioning, in order to carry out one or more of the following procedures:"
 * TS 29.522 V19.7.0 clause 4.4.29.4.3: “- within the "afId" attribute, the identifier of the AF that is sending the request;”
 * TS 29.522 V19.7.0 clause 4.4.29.4.3: “- within the "mbsSessAssistInfo" attribute, the MBS Session Assistance information to be provisioned; and”
 * TS 29.522 V19.7.0 clause 4.4.29.4.3: “- within the "suppFeat" attribute, the features supported by the AF, which shall include the support of the "5MBS2" feature.”
 * TS 23.247 V19.3.0 clause 7.2.9: "After the AF obtains the MBS Session ID of a multicast MBS Session as specified in clauses 7.1.1.2 and 7.1.1.3, the AF may provision the MBS Session assistance information for the UE(s) via NEF to UDM using the procedure of external parameter provisioning as specified clause 4.15.6.2 of TS 23.502 [6] with the following enhancements:"
 */
static bool test_assistance_information_provisioning_needs_the_5mbs2_feature(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;
    const char *assist = "\"mbsSessAssistInfo\":{\"mbsSessAssistData\":[{\"mbsSessionId\":{\"tmgi\":" TMGI "}}]}";
    char body[512];

    snprintf(body, sizeof(body), "{\"afId\":\"af1\",\"suppFeat\":\"1\",%s}", assist);
    req = build(MBS_AF_SC_OP_SESSION_CREATE_MBS_PARAMS_PROVISIONING, AF_API_ROOT, body, emsg);
    if (!req) fprintf(stderr, "%s\n", emsg);
    UT_PTR_NOT_NULL(req);
    UT_STR_EQUAL(req->h.method, "POST");
    UT_STR_EQUAL(req->h.uri, AF_API_ROOT "/3gpp-mbs-session/v1/mbs-pp");
    ogs_sbi_request_free(req);

    snprintf(body, sizeof(body), "{\"afId\":\"af1\",%s}", assist);
    UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_CREATE_MBS_PARAMS_PROVISIONING, AF_API_ROOT, body, emsg));
    AF_CONTAINS(emsg, "5MBS2");
    snprintf(body, sizeof(body), "{\"afId\":\"af1\",\"suppFeat\":\"2\",%s}", assist);
    UT_PTR_NULL(build(MBS_AF_SC_OP_SESSION_CREATE_MBS_PARAMS_PROVISIONING, AF_API_ROOT, body, emsg));
    /* authorization data and assistance information are provisioned by one request when the AF wants both */
    snprintf(body, sizeof(body), "{\"afId\":\"af1\",\"suppFeat\":\"1\",\"mbsSessAuthData\":" PP_AUTH ",%s}", assist);
    req = build(MBS_AF_SC_OP_SESSION_CREATE_MBS_PARAMS_PROVISIONING, AF_API_ROOT, body, emsg);
    UT_PTR_NOT_NULL(req);
    ogs_sbi_request_free(req);
    return true;
}

/*
 * The provisioning is updated with a PUT of the MbsPpData, or modified with a PATCH of the MbsPpDataPatch
 * Cases: 746cd34f9111 0bff9de2142c bef0f89808b4 7064730ff338 12fc0b77909b
 * TS 29.522 V19.7.0 clause 5.20.2.7.3.2: "This method enables an AF to request the update of an existing Individual MBS Parameters Provisioning resource at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “In order to request the update of an existing "Individual MBS Parameters Provisioning" resource for the purpose of MBS Session Authorization information provisioning for a multicast MBS group, an AF shall trigger the Nnef_MBSSession API by sending to the NEF either:”
 * TS 29.522 V19.7.0 clause 4.4.29.4.3: “In order to request the update or deletion of an existing "Individual MBS Parameters Provisioning" resource for the purpose of MBS Session Assistance information provisioning/update/deletion for multicast MBS sessions, an AF shall trigger the Nnef_MBSSession API by reusing the same update/deletion”
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “- an HTTP PUT request targeting the concerned "Individual MBS Parameters Provisioning" resource with the request body including the MbsPpData data structure; or”
 * TS 29.522 V19.7.0 clause 4.4.29.4.3: “In order to request the update or deletion of an existing "Individual MBS Parameters Provisioning" resource for the purpose of MBS Session Assistance information provisioning/update/deletion for multicast MBS sessions, an AF shall trigger the Nnef_MBSSession API by reusing the same update/deletion procedures defined in clause 4.4.29.4.2.”
 */
static bool test_parameters_provisioning_is_updated_with_a_put(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_UPDATE_IND_MBS_PARAMS_PROVISIONING, "PUT", "/mbs-pp/{mbsPpId}", "application/json", PP_REQ, 200, PP_REQ, 204, false, true};

    return run_op_case(&c);
}

/*
 * The provisioning is modified with a PATCH of the MbsPpDataPatch
 * Cases: 890b218971fb
 * TS 29.522 V19.7.0 clause 5.20.2.7.3.3: "This method enables an AF to request the modification of an existing Individual MBS Parameters Provisioning resource at the NEF."
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “- an HTTP PATCH request targeting the concerned "Individual MBS Parameters Provisioning" resource with the request body including the MbsPpDataPatch data structure.”
 */
static bool test_parameters_provisioning_is_modified_with_a_patch(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_MODIFY_IND_MBS_PARAMS_PROVISIONING, "PATCH", "/mbs-pp/{mbsPpId}", "application/merge-patch+json", PP_PATCH, 200, PP_REQ, 204, false, true};

    return run_op_case(&c);
}

/*
 * The provisioning is deleted with a DELETE of the Individual MBS Parameters Provisioning
 * Cases: 2d11636009fe 3c27cfffba82 7fb9ab1eb418 a2b72fc7c0a7 aefdd68cf77b
 * TS 29.522 V19.7.0 clause 5.20.2.7.3.4: "This method enables an AF to request the deletion of an existing Individual MBS Parameters Provisioning resource at the NEF."
 * TS 29.522 V19.7.0 clause 5.20.2.7.3.4: "This method shall support the URI query parameters specified in table 5.20.2.7.3.4-1."
 * TS 29.522 V19.7.0 clause 5.20.2.7.3.4: "This method shall support the request data structures specified in table 5.20.2.7.3.4-2 and the response data structures and response codes specified in table 5.20.2.7.3.4-3."
 * TS 29.522 V19.7.0 clause 4.4.29.4.2: “In order to request the deletion of an existing "Individual MBS Parameters Provisioning" resource for the purpose of MBS Session Authorization information provisioning for a multicast MBS group, an AF shall trigger the Nnef_MBSSession API by sending an HTTP DELETE request targeting the concerned "I”
 * TS 29.522 V19.7.0 clause 5.20.2.7.3.4: "n/a | | | 204 No Content | Successful case. The concerned Individual MBS Parameters Provisioning resource is successfully deleted."
 */
static bool test_parameters_provisioning_is_deleted_with_a_delete(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_SESSION_DELETE_IND_MBS_PARAMS_PROVISIONING, "DELETE", "/mbs-pp/{mbsPpId}", NULL, NULL, 204, NULL, 0, false, true};

    return run_op_case(&c);
}

static const unit_test_t nnef_mbssession_tests[] = {
    { .name = "nnef-mbssession: create is a post of the create request on the sessions collection [c93e16e16f7d 9d2ca84c1cbb d33d89e2be3e]",
      .fn = test_create_is_a_post_of_the_create_request_on_the_sessions_collection },
    { .name = "nnef-mbssession: the creation follows the rules of the session attributes [c8ac258382a8 1c40e1a2750b]",
      .fn = test_create_follows_the_rules_of_the_session_attributes },
    { .name = "nnef-mbssession: the associated session id of a broadcast session needs the 5MBS2 feature [53f2b4ff6a66]",
      .fn = test_associated_session_id_needs_the_5mbs2_feature },
    { .name = "nnef-mbssession: the creation response has what the request asked for",
      .fn = test_create_response_has_what_the_request_asked_for },
    { .name = "nnef-mbssession: update is a patch of the individual session resource [56a44cea9397 fe53d865b0b7 e38722f39e5e]",
      .fn = test_update_is_a_patch_of_the_individual_session_resource },
    { .name = "nnef-mbssession: only the modifiable attributes of a session are patched [a869e35f6333 9adf5412176c]",
      .fn = test_only_the_modifiable_attributes_of_a_session_are_patched },
    { .name = "nnef-mbssession: delete is a delete of the individual session resource [2568a0b06722 6ba5cd3b88db 5a7e53591712]",
      .fn = test_delete_is_a_delete_of_the_individual_session_resource },
    { .name = "nnef-mbssession: status subscribe is a post on the subscriptions collection [696124716b95 5f35e83581d9]",
      .fn = test_status_subscribe_is_a_post_on_the_subscriptions_collection },
    { .name = "nnef-mbssession: the subscription URI is built from the session URI [c64ac13a847c]",
      .fn = test_session_subscription_uri_is_built_from_the_session_uri },
    { .name = "nnef-mbssession: status subscription is read with a get of its resource [8ded97736bbf 044846dba5de]",
      .fn = test_status_subscription_is_read_with_a_get_of_its_resource },
    { .name = "nnef-mbssession: status unsubscribe is a delete of the subscription [997a383e6152 21d6ebc7a4fd]",
      .fn = test_status_unsubscribe_is_a_delete_of_the_subscription },
    { .name = "nnef-mbssession: the status notification is acknowledged with 204 [1ab18304bcdd 0ea72f6d75ba 0fa645db8968]",
      .fn = test_status_notification_is_acknowledged_with_204 },
    { .name = "nnef-mbssession: parameters provisioning is a post on the mbs pp collection [257ebf957a94 c2b930c78771]",
      .fn = test_parameters_provisioning_is_a_post_on_the_mbs_pp_collection },
    { .name = "nnef-mbssession: the assistance information provisioning needs 5MBS2 [7a86cfb87447 5aad0c223693]",
      .fn = test_assistance_information_provisioning_needs_the_5mbs2_feature },
    { .name = "nnef-mbssession: parameters provisioning is updated with a put [746cd34f9111 0bff9de2142c]",
      .fn = test_parameters_provisioning_is_updated_with_a_put },
    { .name = "nnef-mbssession: parameters provisioning is modified with a patch [890b218971fb]",
      .fn = test_parameters_provisioning_is_modified_with_a_patch },
    { .name = "nnef-mbssession: parameters provisioning is deleted with a delete [2d11636009fe 3c27cfffba82]",
      .fn = test_parameters_provisioning_is_deleted_with_a_delete },
};

__attribute__ ((constructor))
static void _init_nnef_mbssession_tests()
{
    size_t i;

    for (i = 0; i < sizeof(nnef_mbssession_tests) / sizeof(*nnef_mbssession_tests); i++) register_unit_test(&nnef_mbssession_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
