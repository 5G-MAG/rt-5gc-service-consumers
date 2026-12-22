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

/* Supported feature numbers (TS 29.522 V19.7.0 tables 5.19.6-1, 5.20.8-1 and TS 29.537 V19.4.0 table 6.2.8-1) */
#define TMGI_FEATURE_NOTIFICATION_WEBSOCKET 1
#define TMGI_FEATURE_NOTIFICATION_TEST_EVENT 2
#define POLICY_AUTH_FEATURE_AREA_SESS_POLICY 1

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

/* ------------------------------------------------------------------------------------------------------------- */

bool _mbs_af_sc_rules_check_request(const mbs_af_sc_op_t *op, const cJSON *body, char *err, size_t err_len)
{
    switch (op->id) {
    case MBS_AF_SC_OP_POLICY_AUTH_CREATE_MBS_APP_SESSION_CTXT:
        return check_policy_auth_create(body, err, err_len);
    case MBS_AF_SC_OP_TMGI_ALLOCATE_TMGI:
        return check_tmgi_allocate(body, err, err_len);
    default:
        break;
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
    default:
        break;
    }
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
