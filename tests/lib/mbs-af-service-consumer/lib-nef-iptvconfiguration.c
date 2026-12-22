/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The AF as the consumer of the IPTVConfiguration API of the NEF.
 * Basis: 3GPP TS 29.522 V19.7.0, clauses 4.4.18 and 5.9.
 * Baseline: TS 29.522 V19.7.0
 */
#include <string.h>

#include "af-op-util.h"

#define IPTV_REQ "{\"gpsi\":\"msisdn-41791234567\",\"afAppId\":\"app1\",\"multiAccCtrls\":{\"m1\":{\"multicastV4Addr\":\"232.1.1.1\"," \
                 "\"accStatus\":\"FULLY_ALLOWED\"}},\"suppFeat\":\"0\"}"
#define IPTV_PATCH "{\"multiAccCtrls\":{\"m1\":{\"multicastV4Addr\":\"232.1.1.1\",\"accStatus\":\"NO_ALLOWED\"}}}"

static ogs_sbi_request_t *build(mbs_af_sc_op_id_t op, const char *target, const char *body_json, char *emsg)
{
    cJSON *body = body_json ? cJSON_Parse(body_json) : NULL;
    ogs_sbi_request_t *req = mbs_af_sc_request_build(op, target, body, emsg, MBS_AF_SC_ERR_LEN);

    if (body) cJSON_Delete(body);
    return req;
}

/*
 * The IPTV configuration is a POST of the IptvConfigData on the IPTV Configurations resource of the AF
 * Cases: a56a4764357f
 * TS 29.522 V19.7.0 clause 4.4.18: “In order to configure IPTV information, the AF shall send an HTTP POST message to the NEF to the resource "IPTV Configurations", the HTTP POST request message body shall include the IptvConfigData data structure that shall include:”
 * TS 29.522 V19.7.0 clause 4.4.18: “a) identification of an individual UE via a "gpsi" attribute; or”
 * TS 29.522 V19.7.0 clause 4.4.18: “b) identification of a group of UE(s) via a "exterGroupId" attribute;”
 * TS 29.522 V19.7.0 clause 4.4.18: “- a list of Multicast Access Control as "multiAccCtrls" attribute;”
 * TS 29.522 V19.7.0 clause 4.4.18: “- an DNN as "dnn" attribute;”
 * TS 29.522 V19.7.0 clause 4.4.18: “- an S-NSSAI as "snssai" attribute; and”
 * TS 29.522 V19.7.0 clause 5.9.2.3.2: “NOTE: Only one of the "gpsi" or "exterGroupId" attribute shall be provided.”
 * TS 29.522 V19.7.0 clause 5.9.2.3.2: "afAppId | string | M | 1 | Identifies an application."
 */
static bool test_iptv_configuration_is_a_post_of_the_iptv_config_data(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_IPTV_CREATE_NEW_SUBSCRIPTION, "POST", "/{afId}/configurations", "application/json", IPTV_REQ, 201, IPTV_REQ, 0, true, false};
    char emsg[MBS_AF_SC_ERR_LEN];
    ogs_sbi_request_t *req;

    UT_BOOL_TRUE(run_op_case(&c));
    /* the UE or the group, not both and not neither */
    UT_PTR_NULL(build(c.op, AF_API_ROOT "/3gpp-iptvconfiguration/v1/af1/configurations",
        "{\"gpsi\":\"msisdn-41791234567\",\"exterGroupId\":\"extgid-g1@example.com\",\"afAppId\":\"app1\","
        "\"multiAccCtrls\":{\"m1\":{\"accStatus\":\"FULLY_ALLOWED\"}},\"suppFeat\":\"0\"}", emsg));
    AF_CONTAINS(emsg, "exactly one of gpsi and exterGroupId");
    UT_PTR_NULL(build(c.op, AF_API_ROOT "/3gpp-iptvconfiguration/v1/af1/configurations",
        "{\"afAppId\":\"app1\",\"multiAccCtrls\":{\"m1\":{\"accStatus\":\"FULLY_ALLOWED\"}},\"suppFeat\":\"0\"}", emsg));
    AF_CONTAINS(emsg, "exactly one of gpsi and exterGroupId");
    /* the application and the access control list are named */
    UT_PTR_NULL(build(c.op, AF_API_ROOT "/3gpp-iptvconfiguration/v1/af1/configurations",
        "{\"gpsi\":\"msisdn-41791234567\",\"multiAccCtrls\":{\"m1\":{\"accStatus\":\"FULLY_ALLOWED\"}},\"suppFeat\":\"0\"}", emsg));
    AF_CONTAINS(emsg, "afAppId");
    UT_PTR_NULL(build(c.op, AF_API_ROOT "/3gpp-iptvconfiguration/v1/af1/configurations",
        "{\"gpsi\":\"msisdn-41791234567\",\"afAppId\":\"app1\",\"multiAccCtrls\":{},\"suppFeat\":\"0\"}", emsg));
    AF_CONTAINS(emsg, "multiAccCtrls");
    /* the DNN, the S-NSSAI and the MTC provider are optional */
    req = build(c.op, AF_API_ROOT "/3gpp-iptvconfiguration/v1/af1/configurations",
        "{\"exterGroupId\":\"extgid-g1@example.com\",\"afAppId\":\"app1\",\"dnn\":\"iptv\",\"snssai\":{\"sst\":1},"
        "\"multiAccCtrls\":{\"m1\":{\"accStatus\":\"PREVIEW_ALLOWED\"}},\"suppFeat\":\"0\"}", emsg);
    if (!req) fprintf(stderr, "%s\n", emsg);
    UT_PTR_NOT_NULL(req);
    ogs_sbi_request_free(req);
    return true;
}

/*
 * The individual IPTV configuration is read, updated and deleted at the URI of the resource
 * TS 29.522 V19.7.0 clause 4.4.18: “In order to delete an existing individual IPTV configuration, the AF shall send an HTTP DELETE message to the NEF to the resource "Individual IPTV Configuration".”
 */
static bool test_iptv_configuration_is_read_updated_and_deleted_by_its_uri(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_IPTV_DELETE_AN_SUBSCRIPTION, "DELETE", "/{afId}/configurations/{configurationId}", NULL, NULL, 204, NULL, 0, false, true};

    return run_op_case(&c);
}

/*
 * The individual IPTV configuration is updated with a PUT
 * TS 29.522 V19.7.0 clause 4.4.18: “In order to update an existing individual IPTV configuration, the AF shall send an HTTP PUT or HTTP PATCH message to the NEF to the resource "Individual IPTV Configuration" requesting to change the subscription.”
 */
static bool test_iptv_configuration_is_updated_with_a_put(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_IPTV_FULLY_UPDATE_AN_SUBSCRIPTION, "PUT", "/{afId}/configurations/{configurationId}", "application/json", IPTV_REQ, 200, IPTV_REQ, 204, false, true};

    return run_op_case(&c);
}

/*
 * The individual IPTV configuration is updated with a PATCH
 * TS 29.522 V19.7.0 clause 4.4.18: “In order to update an existing individual IPTV configuration, the AF shall send an HTTP PUT or HTTP PATCH message to the NEF to the resource "Individual IPTV Configuration" requesting to change the subscription.”
 */
static bool test_iptv_configuration_is_updated_with_a_patch(unit_test_ctx *ctx)
{
    op_case_t c = {MBS_AF_SC_OP_IPTV_PARTIAL_UPDATE_AN_SUBSCRIPTION, "PATCH", "/{afId}/configurations/{configurationId}", "application/merge-patch+json", IPTV_PATCH, 200, IPTV_REQ, 204, false, true};

    return run_op_case(&c);
}

static const unit_test_t nef_iptvconfiguration_tests[] = {
    { .name = "nef-iptvconfiguration: iptv configuration is a post of the iptv config data [a56a4764357f]",
      .fn = test_iptv_configuration_is_a_post_of_the_iptv_config_data },
    { .name = "nef-iptvconfiguration: iptv configuration is read updated and deleted by its uri",
      .fn = test_iptv_configuration_is_read_updated_and_deleted_by_its_uri },
    { .name = "nef-iptvconfiguration: iptv configuration is updated with a put",
      .fn = test_iptv_configuration_is_updated_with_a_put },
    { .name = "nef-iptvconfiguration: iptv configuration is updated with a patch",
      .fn = test_iptv_configuration_is_updated_with_a_patch },
};

__attribute__ ((constructor))
static void _init_nef_iptvconfiguration_tests()
{
    size_t i;

    for (i = 0; i < sizeof(nef_iptvconfiguration_tests) / sizeof(*nef_iptvconfiguration_tests); i++) register_unit_test(&nef_iptvconfiguration_tests[i]);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
