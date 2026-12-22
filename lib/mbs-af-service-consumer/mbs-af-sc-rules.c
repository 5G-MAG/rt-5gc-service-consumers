/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

#include <stdio.h>
#include <string.h>

#include "ogs-core.h"

#include "mbs-af-sc-rules.h"

/* Supported feature numbers (TS 29.522 V19.7.0 tables 5.19.6-1 and 5.20.6-1, TS 29.537 V19.4.0 table 6.2.8-1) */
#define TMGI_FEATURE_NOTIFICATION_WEBSOCKET 1
#define TMGI_FEATURE_NOTIFICATION_TEST_EVENT 2
#define POLICY_AUTH_FEATURE_AREA_SESS_POLICY 1
#define SESSION_FEATURE_5MBS2 1
#define SESSION_FEATURE_ENNB1 3

static const cJSON *attr(const cJSON *obj, const char *name)
{
    return obj ? cJSON_GetObjectItemCaseSensitive((cJSON*)obj, name) : NULL;
}

static const char *attr_str(const cJSON *obj, const char *name)
{
    const cJSON *item = attr(obj, name);

    return cJSON_IsString(item) ? item->valuestring : NULL;
}

bool mbs_af_sc_feature_supported(const char *supp_feat, int feature_number)
{
    size_t len, digit;
    int bit, v;
    char c;

    if (!supp_feat || feature_number < 1) return false;
    len = strlen(supp_feat);
    /* the last character of the string carries features 1 to 4, and the characters to its left the higher ones
     * Basis: 3GPP TS 29.571 V19.8.0, clause 5.2.2. */
    digit = (size_t)(feature_number - 1) / 4;
    bit = (feature_number - 1) % 4;
    if (digit >= len) return false;
    c = supp_feat[len - 1 - digit];
    if (c >= '0' && c <= '9') v = c - '0';
    else if (c >= 'a' && c <= 'f') v = 10 + c - 'a';
    else if (c >= 'A' && c <= 'F') v = 10 + c - 'A';
    else return false;
    return (v >> bit) & 1;
}

static bool fail_msg(char *err, size_t err_len, const char *msg)
{
    if (err && err_len) snprintf(err, err_len, "%s", msg);
    return false;
}

/* Is every feature that the response announces one that the request announced? */
static bool features_subset(const char *response_feat, const char *request_feat)
{
    int n;

    for (n = 1; n <= 64; n++) {
        if (mbs_af_sc_feature_supported(response_feat, n) && !mbs_af_sc_feature_supported(request_feat, n)) {
            return false;
        }
    }
    return true;
}

/* ---- Npcf_MBSPolicyAuthorization */

static bool check_policy_auth_create(const cJSON *body, char *err, size_t err_len)
{
    /* The areaSessPolId is assigned by the PCF and contactPcfInd is returned by it: neither is part of a request. */
    /* Basis: 3GPP TS 29.537 V19.4.0, clause 6.2.6.2.2. */
    if (attr(body, "areaSessPolId")) {
        return fail_msg(err, err_len, "areaSessPolId may be present only in the response to a creation request");
    }
    if (attr(body, "contactPcfInd")) {
        return fail_msg(err, err_len, "contactPcfInd may be present only in the response to an update request");
    }
    /* reqForLocDepMbs belongs to the AreaSessPolicy feature, which the AF has to announce in suppFeat. */
    /* Basis: 3GPP TS 29.537 V19.4.0, clauses 5.3.2.2.2 and 6.2.8. */
    if (attr(body, "reqForLocDepMbs") &&
        !mbs_af_sc_feature_supported(attr_str(body, "suppFeat"), POLICY_AUTH_FEATURE_AREA_SESS_POLICY)) {
        return fail_msg(err, err_len, "reqForLocDepMbs needs the AreaSessPolicy feature announced in suppFeat");
    }
    return true;
}

static void check_policy_auth_create_response(const cJSON *request_body, mbs_af_sc_result_t *res)
{
    const cJSON *rb = attr(request_body, "reqForLocDepMbs");

    /* The PCF answers a location dependent request with the Area Session Policy ID. */
    /* Basis: 3GPP TS 29.537 V19.4.0, clause 6.2.6.2.2. */
    if (cJSON_IsTrue(rb) && !attr(res->body, "areaSessPolId")) {
        snprintf(res->error, sizeof(res->error), "the response lacks the areaSessPolId that a request with "
                                                 "reqForLocDepMbs set to true needs");
    } else if (attr(res->body, "contactPcfInd")) {
        snprintf(res->error, sizeof(res->error), "contactPcfInd is part of the response to an update request only");
    }
}

static void check_policy_auth_update_response(const cJSON *request_body, mbs_af_sc_result_t *res)
{
    if (attr(res->body, "areaSessPolId")) {
        snprintf(res->error, sizeof(res->error), "areaSessPolId is part of the response to a creation request only");
    }
}

/* ---- Nnef_MBSTMGI */

static bool check_tmgi_allocate(const cJSON *body, char *err, size_t err_len)
{
    const char *supp = attr_str(body, "suppFeat");

    /* The service area is given in one of two forms. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clause 5.19.5.2.2. */
    if (attr(body, "mbsServiceArea") && attr(body, "extMbsServiceArea")) {
        return fail_msg(err, err_len, "mbsServiceArea and extMbsServiceArea are mutually exclusive");
    }
    /* The test notification and the Websocket delivery are features that the AF announces. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clauses 5.19.5.2.2 and 5.19.6. */
    if (attr(body, "requestTestNotification") &&
        !mbs_af_sc_feature_supported(supp, TMGI_FEATURE_NOTIFICATION_TEST_EVENT)) {
        return fail_msg(err, err_len, "requestTestNotification needs the Notification_test_event feature in suppFeat");
    }
    if (attr(body, "websockNotifConfig")) {
        if (!mbs_af_sc_feature_supported(supp, TMGI_FEATURE_NOTIFICATION_WEBSOCKET)) {
            return fail_msg(err, err_len, "websockNotifConfig needs the Notification_websocket feature in suppFeat");
        }
        if (!mbs_af_sc_feature_supported(supp, TMGI_FEATURE_NOTIFICATION_TEST_EVENT)) {
            return fail_msg(err, err_len, "the Notification_websocket feature requires the Notification_test_event "
                                          "feature");
        }
    }
    return true;
}

static void check_tmgi_allocate_response(const cJSON *request_body, mbs_af_sc_result_t *res)
{
    const char *req_feat = attr_str(request_body, "suppFeat");
    const char *rsp_feat = attr_str(res->body, "suppFeat");

    /* The features of the response are those that both the AF and the NEF support. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clause 5.19.5.2.3. */
    if (rsp_feat && !features_subset(rsp_feat, req_feat)) {
        snprintf(res->error, sizeof(res->error), "suppFeat of the response announces features that the request did not");
    } else if (!req_feat && rsp_feat) {
        snprintf(res->error, sizeof(res->error), "suppFeat is in the response although the request had none");
    }
}

/* ---- Nnef_MBSSession */

static bool attr_is(const cJSON *obj, const char *name, const char *value)
{
    const char *v = attr_str(obj, name);

    return v && !strcmp(v, value);
}

static bool check_session_create(const cJSON *body, char *err, size_t err_len)
{
    const cJSON *session = attr(body, "mbsSession");
    const char *supp = attr_str(body, "suppFeat");

    /* A TMGI allocation is requested for a session whose identifier does not hold a TMGI already. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clause 4.4.29.3.2. */
    if (cJSON_IsTrue(attr(session, "tmgiAllocReq")) && attr(attr(session, "mbsSessionId"), "tmgi")) {
        return fail_msg(err, err_len, "tmgiAllocReq is for a session whose mbsSessionId has no TMGI");
    }
    /* The activity status and the any UE indication are of a multicast session, the FSA list of a broadcast one. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clause 4.4.29.3.2. */
    if (attr_is(session, "serviceType", "BROADCAST") &&
        (attr(session, "activityStatus") || attr(session, "anyUeInd"))) {
        return fail_msg(err, err_len, "activityStatus and anyUeInd are for a multicast MBS session");
    }
    if (attr_is(session, "serviceType", "MULTICAST") && attr(session, "mbsFsaIdList")) {
        return fail_msg(err, err_len, "mbsFsaIdList is for a broadcast MBS session");
    }
    /* The associated session and the RedCap information belong to the 5MBS2 feature. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.29.3.2 and 5.20.6. */
    if ((attr(session, "associatedSessionId") || attr(session, "nrRedCapUeInfo")) &&
        !mbs_af_sc_feature_supported(supp, SESSION_FEATURE_5MBS2)) {
        return fail_msg(err, err_len, "associatedSessionId and nrRedCapUeInfo need the 5MBS2 feature in suppFeat");
    }
    return true;
}

static bool check_session_update(const cJSON *body, char *err, size_t err_len)
{
    static const char *const modifiable[] = {"/mbsServiceArea", "/extMbsServiceArea", "/mbsServInfo",
                                             "/activityStatus", "/mbsFsaIdList", NULL};
    const cJSON *item;

    /* Only these attributes of an MBS session can be modified. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clause 4.4.29.3.3. */
    cJSON_ArrayForEach(item, body) {
        const char *path = attr_str(item, "path");
        const char *const *m;
        bool allowed = false;

        for (m = modifiable; path && *m; m++) {
            size_t n = strlen(*m);
            if (!strncmp(path, *m, n) && (path[n] == '\0' || path[n] == '/')) allowed = true;
        }
        if (!allowed) {
            return fail_msg(err, err_len, "only mbsServiceArea, mbsServInfo, activityStatus and mbsFsaIdList of an "
                                          "MBS session can be modified");
        }
    }
    return true;
}

static bool check_session_subsc_create(const cJSON *body, char *err, size_t err_len)
{
    /* The subscription made on its own names the MBS session; only one made within the creation of a session does not. */
    /* Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.7. */
    if (!attr(attr(body, "subscription"), "mbsSessionId")) {
        return fail_msg(err, err_len, "the subscription has to name the MBS session in mbsSessionId");
    }
    return true;
}

static bool check_mbs_pp(const cJSON *body, char *err, size_t err_len)
{
    const char *supp = attr_str(body, "suppFeat");

    /* The provisioning is of authorization data or of assistance information. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.29.4.2 and 4.4.29.4.3. */
    if (!attr(body, "mbsSessAuthData") && !attr(body, "mbsSessAssistInfo")) {
        return fail_msg(err, err_len, "mbsSessAuthData or mbsSessAssistInfo has to be given");
    }
    /* The assistance information needs the 5MBS2 feature and the MTC provider the enNB1 feature, announced by the AF. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.29.4.3, 5.20.5.2.6 and 5.20.6. */
    if (attr(body, "mbsSessAssistInfo") && !mbs_af_sc_feature_supported(supp, SESSION_FEATURE_5MBS2)) {
        return fail_msg(err, err_len, "mbsSessAssistInfo needs the 5MBS2 feature in suppFeat");
    }
    if (attr(body, "mtcProviderId") && !mbs_af_sc_feature_supported(supp, SESSION_FEATURE_ENNB1)) {
        return fail_msg(err, err_len, "mtcProviderId needs the enNB1 feature in suppFeat");
    }
    return true;
}

static void check_session_create_response(const cJSON *request_body, mbs_af_sc_result_t *res)
{
    const cJSON *rq = attr(request_body, "mbsSession");
    const cJSON *rs = attr(res->body, "mbsSession");
    const char *req_feat = attr_str(request_body, "suppFeat");
    const char *rsp_feat = attr_str(res->body, "suppFeat");
    const char *missing = NULL;

    /* What the NEF returns follows from what the AF asked for. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clause 4.4.29.3.2; TS 29.571 V19.8.0, clause 5.9.4.6. */
    if (cJSON_IsTrue(attr(rq, "tmgiAllocReq")) && !attr(rs, "tmgi")) missing = "tmgi";
    else if (cJSON_IsTrue(attr(rq, "tmgiAllocReq")) && !attr(rs, "expirationTime")) missing = "expirationTime";
    else if (cJSON_IsTrue(attr(rq, "locationDependent")) && !attr(rs, "areaSessionId")) missing = "areaSessionId";
    else if (cJSON_IsTrue(attr(rq, "ingressTunAddrReq")) && !attr(rs, "ingressTunAddr")) missing = "ingressTunAddr";
    else if (attr(rq, "mbsSessionSubsc") && !attr(rs, "mbsSessionSubsc")) missing = "mbsSessionSubsc";
    if (missing) {
        snprintf(res->error, sizeof(res->error), "the response lacks %s that the request asked for", missing);
    } else if (rsp_feat && !features_subset(rsp_feat, req_feat)) {
        snprintf(res->error, sizeof(res->error), "suppFeat of the response announces features that the request did not");
    }
}

static void check_mbs_pp_response(const cJSON *request_body, mbs_af_sc_result_t *res)
{
    const char *req_feat = attr_str(request_body, "suppFeat");
    const char *rsp_feat = attr_str(res->body, "suppFeat");

    /* The features of the response are those that both the AF and the NEF support. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clause 5.20.5.2.6. */
    if (rsp_feat && !features_subset(rsp_feat, req_feat)) {
        snprintf(res->error, sizeof(res->error), "suppFeat of the response announces features that the request did not");
    }
}

/* ---- Nnef_MBSGroupMsgDelivery */

static bool check_group_msg_create(const cJSON *body, char *err, size_t err_len)
{
    /* The status, the announcement and the area without MBS are what the NEF puts in a response. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clause 5.29.5.2.3. */
    if (attr(body, "delStatus") || attr(body, "mbsUserServAnmt") || attr(body, "servAreaWithoutMbs")) {
        return fail_msg(err, err_len, "delStatus, mbsUserServAnmt and servAreaWithoutMbs are in responses only");
    }
    return true;
}

/* ---- IPTV configuration */

static bool check_iptv_config(const cJSON *body, char *err, size_t err_len)
{
    /* The configuration applies to one UE or to one group of UEs. */
    /* Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.18 and 5.9.2.3.2. */
    if (!attr(body, "gpsi") == !attr(body, "exterGroupId")) {
        return fail_msg(err, err_len, "exactly one of gpsi and exterGroupId has to be given");
    }
    return true;
}

/* ---- MBS User Data Ingest Session (of the MBSF, and of the NEF that relays it: the data types are the same) */

static bool check_distribution_session_infos(const cJSON *body, char *err, size_t err_len)
{
    const cJSON *infos = attr(body, "mbsDisSessInfos");
    const cJSON *info;
    char msg[MBS_AF_SC_ERR_LEN];

    if (!cJSON_IsObject(infos)) return true;
    cJSON_ArrayForEach(info, infos) {
        const cJSON *obj = attr(info, "objDistrInfo");
        const char *mode = attr_str(obj, "operatingMode"), *acq = attr_str(obj, "objAcqMethod");
        const cJSON *ids = attr(obj, "objAcqIds");
        int n;
        const char *want = NULL;

        /* A patch may carry some of the three only: the others are in the session already. */
        if (!mode || !acq || !cJSON_IsArray(ids)) continue;
        n = cJSON_GetArraySize((cJSON*)ids);
        /* The object acquisition identifiers follow from the operating mode and the acquisition method. */
        /* Basis: 3GPP TS 29.580 V19.6.0, clause 6.2.6.2.5 and 3GPP TS 26.502 V19.6.0, clause 6.1. */
        if (!strcmp(mode, "SINGLE")) {
            if (!strcmp(acq, "PUSH") && n != 0) want = "none (OBJECT_SINGLE with the push method)";
            else if (!strcmp(acq, "PULL") && n < 1) want = "at least one (OBJECT_SINGLE with the pull method)";
        } else if (!strcmp(mode, "COLLECTION") || !strcmp(mode, "CAROUSEL")) {
            if (n != 1) want = "one, the object manifest (OBJECT_COLLECTION and OBJECT_CAROUSEL)";
        } else if (!strcmp(mode, "STREAMING")) {
            if (n < 1) want = "at least one, the Application Service Entry Point (OBJECT_STREAMING)";
        }
        if (want) {
            snprintf(msg, sizeof(msg), "mbsDisSessInfos %.60s: objAcqIds has to carry %s", info->string ? info->string : "", want);
            return fail_msg(err, err_len, msg);
        }
    }
    return true;
}

static bool check_session_status_notification(const cJSON *body, char *err, size_t err_len)
{
    const cJSON *report;

    /* An event report carries the information that belongs to its type. */
    /* Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.10. */
    cJSON_ArrayForEach(report, attr(attr(body, "eventList"), "eventReportList")) {
        if (attr_is(report, "eventType", "INGRESS_TUNNEL_ADD_CHANGE") && !attr(report, "ingressTunAddrInfo")) {
            return fail_msg(err, err_len, "an INGRESS_TUNNEL_ADD_CHANGE event has ingressTunAddrInfo");
        }
        if (attr_is(report, "eventType", "BROADCAST_DELIVERY_STATUS") && !attr(report, "broadcastDelStatus")) {
            return fail_msg(err, err_len, "a BROADCAST_DELIVERY_STATUS event has broadcastDelStatus");
        }
    }
    return true;
}

/* ------------------------------------------------------------------------------------------------------------- */

bool _mbs_af_sc_rules_check_request(const mbs_af_sc_op_t *op, const cJSON *body, char *err, size_t err_len)
{
    switch (op->id) {
    case MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT:
        return check_policy_auth_create(body, err, err_len);
    case MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI:
        return check_tmgi_allocate(body, err, err_len);
    case MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION:
        return check_session_create(body, err, err_len);
    case MBS_AF_SC_OP_SESSION_MODIFY_IND_MBS_SESSION:
        return check_session_update(body, err, err_len);
    case MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSIONS_SUBSC:
        return check_session_subsc_create(body, err, err_len);
    case MBS_AF_SC_OP_SESSION_CREATE_MBS_PARAMS_PROVISIONING:
    case MBS_AF_SC_OP_SESSION_UPDATE_IND_MBS_PARAMS_PROVISIONING:
        return check_mbs_pp(body, err, err_len);
    case MBS_AF_SC_OP_GROUP_MSG_CREATE_MBS_GROUP_MSG_DELIVERY:
        return check_group_msg_create(body, err, err_len);
    case MBS_AF_SC_OP_UD_INGEST_CREATE_MBS_USER_DATA_INGEST_SESSION:
    case MBS_AF_SC_OP_UD_INGEST_UPDATE_INDIV_MBS_USER_DATA_INGEST_SESSION:
    case MBS_AF_SC_OP_UD_INGEST_MODIFY_INDIV_MBS_USER_DATA_INGEST_SESSION:
    case MBS_AF_SC_OP_MBSF_UD_INGEST_CREATE_MBS_USER_DATA_ING_SESSION:
    case MBS_AF_SC_OP_MBSF_UD_INGEST_UPDATE_IND_MBS_USER_DATA_ING_SESSION:
    case MBS_AF_SC_OP_MBSF_UD_INGEST_MODIFY_IND_MBS_USER_DATA_ING_SESSION:
        return check_distribution_session_infos(body, err, err_len);
    case MBS_AF_SC_OP_IPTV_CREATE_NEW_SUBSCRIPTION:
    case MBS_AF_SC_OP_IPTV_FULLY_UPDATE_AN_SUBSCRIPTION:
        return check_iptv_config(body, err, err_len);
    default:
        break;
    }
    return true;
}

bool _mbs_af_sc_rules_check_notification(const mbs_af_sc_callback_t *cb, const cJSON *body, char *err, size_t err_len)
{
    if (cb->id == MBS_AF_SC_CB_SESSION_MBS_SESSION_STATUS_NOTIFICATION) {
        return check_session_status_notification(body, err, err_len);
    }
    return true;
}

void _mbs_af_sc_rules_check_response(const mbs_af_sc_op_t *op, const cJSON *request_body, mbs_af_sc_result_t *result)
{
    if (!result->body) return;
    switch (op->id) {
    case MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT:
        check_policy_auth_create_response(request_body, result);
        break;
    case MBS_AF_SC_OP_POLICY_AUTH_MODIFY_MBS_APP_SESSION_CTXT:
        check_policy_auth_update_response(request_body, result);
        break;
    case MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI:
        check_tmgi_allocate_response(request_body, result);
        break;
    case MBS_AF_SC_OP_SESSION_CREATE_MBS_SESSION:
        check_session_create_response(request_body, result);
        break;
    case MBS_AF_SC_OP_SESSION_CREATE_MBS_PARAMS_PROVISIONING:
        check_mbs_pp_response(request_body, result);
        break;
    default:
        break;
    }
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
