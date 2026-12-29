/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF as the consumer of Nnef_MBSGroupMsgDelivery of the NEF: the MBS group message deliveries and their notifications.
 * Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.29.7 and 5.29.
 * Baseline: TS 29.522 V19.7.0
 */
#include <string.h>

#include "af-op-util.h"

#define GM_REQ "{\"afId\":\"af1\",\"extGroupId\":\"extgid-g1@example.com\",\"payload\":\"AAEC\",\"mbsServArea\":" TAI_AREA "," \
               "\"startTime\":\"2026-12-22T10:00:00Z\",\"endTime\":\"2026-12-22T11:00:00Z\",\"notifUri\":\"https://af.example.com/gm\"}"
#define GM_RSP "{\"extGroupId\":\"extgid-g1@example.com\",\"payload\":\"AAEC\",\"mbsServArea\":" TAI_AREA "," \
               "\"startTime\":\"2026-12-22T10:00:00Z\",\"endTime\":\"2026-12-22T11:00:00Z\",\"notifUri\":\"https://af.example.com/gm\"," \
               "\"delStatus\":true}"
#define GM_PATCH "{\"payload\":\"AAEC\"}"

static ogs_sbi_request_t *build(mbs_af_sc_op_id_t op, const char *target, const char *body_json, char *emsg)
{
    cJSON *body = body_json ? cJSON_Parse(body_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build(op, target, body, emsg, MBS_AF_SC_ERR_LEN);

    if (body) cJSON_Delete(body);
    return req;
}

/*
 * The creation of an MBS Group Message Delivery is a POST of the MbsGroupMsgDel on the collection
 * Cases: a8d2ee1ec74a 356a871cc6d0 3a827cb78f2c b9de61709bac
 * TS 29.522 V19.7.0 clause 4.4.29.7.1: "The procedures described in the clauses below are used by an AF to request and manage MBS Group Message Delivery as defined in clauses 6.15 and 7.5 of 3GPP TS 23.247 [53]."
 * TS 29.522 V19.7.0 clause 4.4.29.7.2: "This procedure is used by an AF to request the creation of an MBS Group Message Delivery at the NEF (see also clause 7.5.1 of 3GPP TS 23.247 [53])."
 * TS 29.522 V19.7.0 clause 4.4.29.7.2: “In order to request the creation of an MBS Group Message Delivery, an AF shall invoke the Nnef_MBSGroupMsgDelivery_Create service operation by sending an HTTP POST request message to the NEF, targeting the "MBS Group Message Deliveries" collection resource, with the request body including the MbsGr”
 * TS 29.522 V19.7.0 clause 5.29.2.2.3.2: "This method enables an AF to request the creation of an MBS Group Message Delivery at the NEF."
 */
static bool test_create_is_a_post_of_the_group_message_delivery(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_GROUP_MSG_CREATE_MBS_GROUP_MSG_DELIVERY, "POST", "/deliveries", "application/json", GM_REQ, 201, GM_RSP, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];

    UT_BOOL_TRUE(run_op_case(&c));
    /* the group, the payload, the area, the times and the notification URI are mandatory */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"payload\":\"AAEC\",\"mbsServArea\":" TAI_AREA ",\"startTime\":\"2026-12-22T10:00:00Z\","
                      "\"endTime\":\"2026-12-22T11:00:00Z\",\"notifUri\":\"https://af.example.com/gm\"}", emsg));
    AF_CONTAINS(emsg, "extGroupId");
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"extGroupId\":\"extgid-g1@example.com\",\"mbsServArea\":" TAI_AREA ",\"startTime\":\"2026-12-22T10:00:00Z\","
                      "\"endTime\":\"2026-12-22T11:00:00Z\",\"notifUri\":\"https://af.example.com/gm\"}", emsg));
    AF_CONTAINS(emsg, "payload");
    /* the status of the delivery is what the NEF reports: it is not sent in a request */
    UT_PTR_NULL(build(c.op, AF_API_ROOT, "{\"afId\":\"af1\",\"delStatus\":true,\"extGroupId\":\"extgid-g1@example.com\",\"payload\":\"AAEC\","
                      "\"mbsServArea\":" TAI_AREA ",\"startTime\":\"2026-12-22T10:00:00Z\",\"endTime\":\"2026-12-22T11:00:00Z\","
                      "\"notifUri\":\"https://af.example.com/gm\"}", emsg));
    AF_CONTAINS(emsg, "responses only");
    return true;
}

/*
 * The retrieval of an MBS Group Message Delivery is a GET of the Individual MBS Group Message Delivery
 * Cases: 1b5741f69d3e 4f0615fe24c7 1f58bf6d1414 5c3731b130cd
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.1: “This method allows an AF to retrieve an existing "Individual MBS Group Message Delivery" resource at the NEF.”
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.1: "This method shall support the URI query parameters specified in table 5.29.2.3.3.1-1."
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.1: “MbsGroupMsgDel | M | 1 | 200 OK | Successful case. The requested "Individual MBS Group Message Delivery" resource is successfully returned.”
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.1: "This method shall support the request data structures specified in table 5.29.2.3.3.1-2 and the response data structures and response codes specified in table 5.29.2.3.3.1-3."
 */
static bool test_retrieve_is_a_get_of_the_individual_delivery(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_GROUP_MSG_GET_MBS_GROUP_MSG_DELIVERY, "GET", "/deliveries/{delRef}", NULL, NULL, 200, GM_RSP, 0, false, true};

    return run_op_case(&c);
}

/*
 * The modification of an MBS Group Message Delivery is a PATCH of the MbsGroupMsgDelPatch
 * Cases: a17460e76f2e 2ad93127a5c8 f90e8131b6aa 21ff89bf860e
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.2: “Successful response. The "Individual MBS Group Message Delivery" resource is successfully modified and no content is returned in the response body.”
 * TS 29.522 V19.7.0 clause 4.4.29.7.3: “This procedure is used by an AF to request the modification of an existing "Individual MBS Group Message Delivery" resource at the NEF (see also clause 7.5.2 of 3GPP TS 23.247 [53]).”
 * TS 29.522 V19.7.0 clause 4.4.29.7.3: “In order to modify a previously submitted MBS Group Message Delivery, an AF shall invoke the Nnef_MBSGroupMsgDelivery_Update service operation by sending an HTTP PATCH request message to the NEF, targeting the corresponding "Individual MBS Group Message Delivery" resource, with the request body inc”
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.2: “This method enables an AF to request the modification of an existing "Individual MBS Group Message Delivery" resource at the NEF.”
 */
static bool test_update_is_a_patch_of_the_individual_delivery(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_GROUP_MSG_MODIFY_MBS_GROUP_MSG_DELIVERY, "PATCH", "/deliveries/{delRef}", "application/merge-patch+json", GM_PATCH, 200, GM_RSP, 204, false, true};

    return run_op_case(&c);
}

/*
 * The deletion of an MBS Group Message Delivery is a DELETE of the Individual MBS Group Message Delivery
 * Cases: ca2750c134f3 5a7d304b0ffa f7980222b950 5d5a4ec96426 c42197018f1f 6cd294b04899
 * TS 29.522 V19.7.0 clause 4.4.29.7.4: “This procedure is used by an AF to request the deletion of an existing "Individual MBS Group Message Delivery" resource at the NEF (see also clause 7.5.3 of 3GPP TS 23.247 [53]).”
 * TS 29.522 V19.7.0 clause 4.4.29.7.4: “In order to delete a previously submitted MBS Group Message Delivery, an AF shall invoke the Nnef_MBSGroupMsgDelivery_Delete service operation by sending an HTTP DELETE request message to the NEF, targeting the corresponding "Individual MBS Group Message Delivery" resource.”
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.3: “This method enables an AF to request the deletion of an existing "Individual MBS Group Message Delivery" resource at the NEF.”
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.3: "This method shall support the URI query parameters specified in table 5.29.2.3.3.3-1."
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.3: "This method shall support the request data structures specified in table 5.29.2.3.3.3-2 and the response data structures and response codes specified in table 5.29.2.3.3.3-3."
 * TS 29.522 V19.7.0 clause 5.29.2.3.3.3: “n/a | | | 204 No Content | Successful response. The "Individual MBS Group Message Delivery" resource is successfully deleted.”
 */
static bool test_delete_is_a_delete_of_the_individual_delivery(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_GROUP_MSG_DELETE_MBS_GROUP_MSG_DELIVERY, "DELETE", "/deliveries/{delRef}", NULL, NULL, 204, NULL, 0, false, true};

    return run_op_case(&c);
}

/*
 * The AF identifier is sent in the creation of a group message delivery only
 * Cases: 54a0c639111b
 * TS 29.522 V19.7.0 clause 5.29.5.2.3: "afId | string | C | 0..1 | Contains the identifier of the AF that is sending the request. This attribute shall be present only in MBS Group Message Delivery creation requests."
 */
static bool test_the_af_id_is_in_a_creation_only(unit_test_ctx *ctx)
{
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    /* the creation may carry it, and the modification has no such attribute */
    UT_PTR_NOT_NULL(req = build(MBS_AF_SC_OP_GROUP_MSG_CREATE_MBS_GROUP_MSG_DELIVERY, AF_API_ROOT, GM_REQ, emsg));
    ogs_sbi_request_free(req);
    UT_PTR_NULL(build(MBS_AF_SC_OP_GROUP_MSG_MODIFY_MBS_GROUP_MSG_DELIVERY, AF_API_ROOT "/3gpp-mbs-group-msg/v1/deliveries/r1",
                      "{\"afId\":\"af1\",\"payload\":\"AAEC\"}", emsg));
    AF_CONTAINS(emsg, "afId");
    return true;
}

/*
 * The AF acknowledges the status notification of a delivery with 204 and refuses an invalid one
 * Cases: 3f729aca858f a0aee2091500
 * TS 29.522 V19.7.0 clause 4.4.29.7.5: “Upon reception of this notification request and its successful processing, the AF shall send a Nnef_MBSGroupMsgDelivery_StatusNotify response message with an HTTP "204 No Content" status code.”
 * TS 29.522 V19.7.0 clause 4.4.29.7.5: "On failure, the AF shall take proper error handling actions, as specified in clause 5.29.7, and respond to the NEF with an appropriate error status code."
 */
static bool test_status_notification_is_acknowledged_with_204(unit_test_ctx *ctx)
{
    const char *bodies[] = {"{\"delStatus\":true}", "{\"delStatus\":false}", "{}", "{\"delStatus\":\"yes\"}"};
    const int status[] = {204, 204, 400, 400};
    int i;

    for (i = 0; i < 4; i++) {
        cJSON *body = NULL;
        ogs_sbi_request_t *req = af_test_notification("POST", "application/json", bodies[i]);
        ogs_sbi_response_t *rsp = mbs_af_sc_notification_receive(MBS_AF_SC_CB_GROUP_MSG_MBS_GROUP_MSG_DEL_STATUS_NOTIF, req, &body);

        UT_PTR_NOT_NULL(rsp);
        UT_INT_EQUAL(rsp->status, status[i]);
        if (body) cJSON_Delete(body);
        ogs_sbi_response_free(rsp);
        ogs_sbi_request_free(req);
    }
    return true;
}

static const unit_test_t nnef_mbsgroupmsg_tests[] = {
    { .name = "nnef-mbsgroupmsg: create is a post of the group message delivery [a8d2ee1ec74a 356a871cc6d0]",
      .fn = test_create_is_a_post_of_the_group_message_delivery },
    { .name = "nnef-mbsgroupmsg: retrieve is a get of the individual delivery [1b5741f69d3e 4f0615fe24c7]",
      .fn = test_retrieve_is_a_get_of_the_individual_delivery },
    { .name = "nnef-mbsgroupmsg: update is a patch of the individual delivery [a17460e76f2e 2ad93127a5c8 21ff89bf860e]",
      .fn = test_update_is_a_patch_of_the_individual_delivery },
    { .name = "nnef-mbsgroupmsg: delete is a delete of the individual delivery [ca2750c134f3 5a7d304b0ffa]",
      .fn = test_delete_is_a_delete_of_the_individual_delivery },
    { .name = "nnef-mbsgroupmsg: the AF identifier is in a creation only [54a0c639111b]",
      .fn = test_the_af_id_is_in_a_creation_only },
    { .name = "nnef-mbsgroupmsg: the status notification is acknowledged with 204 [3f729aca858f a0aee2091500]",
      .fn = test_status_notification_is_acknowledged_with_204 },
};

__attribute__ ((constructor))
static void _init_nnef_mbsgroupmsg_tests()
{
    size_t i;

    for (i = 0; i < sizeof(nnef_mbsgroupmsg_tests) / sizeof(*nnef_mbsgroupmsg_tests); i++) register_unit_test(&nnef_mbsgroupmsg_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
