/*
 * Unit tests of the JSON Patch built for an update of an MbsQoSReq
 * (TS 29.571 clause 5.9.4.19), run by the mb-smf-sc unit test harness.
 */
#include "mbs-qos-req.c"

#include <string.h>

#include "unit-test.h"

/* The first patch of the list that touches the given path, or NULL */
static const OpenAPI_patch_item_t *__find_patch(const ogs_list_t *patches, const char *path)
{
    _json_patch_t *patch;

    if (!patches) return NULL;
    ogs_list_for_each(patches, patch) {
        if (patch->item && patch->item->path && !strcmp(patch->item->path, path)) return patch->item;
    }
    return NULL;
}

static size_t __count_patches(const ogs_list_t *patches)
{
    size_t count = 0;
    _json_patch_t *patch;

    if (!patches) return 0;
    ogs_list_for_each(patches, patch) count++;
    return count;
}

/*
 * 5qi is the name of the attribute, so the patch that replaces it must point at /5qi.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.19 Table 5.9.4.19-1.
 */
static bool test_qos_req_patch_replaces_5qi_by_its_attribute_name(unit_test_ctx *ctx)
{
    /* TS 29.571 V19.8.0 Table 5.9.4.19-1: "5qi | 5Qi | M | 1 | Represents the required 5QI. |" */
    mb_smf_sc_mbs_qos_req_t before = {.five_qi = 5};
    mb_smf_sc_mbs_qos_req_t after = {.five_qi = 9};

    ogs_list_t *patches = _mbs_qos_req_patch_list(&before, &after);

    UT_SIZE_T_EQUAL(__count_patches(patches), 1);
    const OpenAPI_patch_item_t *item = __find_patch(patches, "/5qi");
    UT_PTR_NOT_NULL(item);
    UT_ENUM_EQUAL(item->op, OpenAPI_patch_operation_replace);
    return true;
}

/*
 * The ARP is carried as reqMbsArp, so a change of its fields must be addressed below /reqMbsArp.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.19 Table 5.9.4.19-1.
 */
static bool test_qos_req_patch_addresses_the_arp_by_its_attribute_name(unit_test_ctx *ctx)
{
    /* TS 29.571 V19.8.0 Table 5.9.4.19-1: "reqMbsArp | Arp | O | 0..1 | Indicates the requested allocation and retention priority. |" */
    mb_smf_sc_arp_t arp_before = {.priority_level = 3, .preemption_capability = ARP_PREEMPT_CAPABILITY_MAY_PREEMPT,
                                  .preemption_vulnerability = ARP_PREEMPT_VULNERABILITY_PREEMPTABLE};
    mb_smf_sc_arp_t arp_after = {.priority_level = 4, .preemption_capability = ARP_PREEMPT_CAPABILITY_MAY_PREEMPT,
                                 .preemption_vulnerability = ARP_PREEMPT_VULNERABILITY_PREEMPTABLE};
    mb_smf_sc_mbs_qos_req_t before = {.five_qi = 5, .req_mbs_arp = &arp_before};
    mb_smf_sc_mbs_qos_req_t after = {.five_qi = 5, .req_mbs_arp = &arp_after};

    ogs_list_t *patches = _mbs_qos_req_patch_list(&before, &after);

    UT_SIZE_T_EQUAL(__count_patches(patches), 1);
    const OpenAPI_patch_item_t *item = __find_patch(patches, "/reqMbsArp/priorityLevel");
    UT_PTR_NOT_NULL(item);
    UT_ENUM_EQUAL(item->op, OpenAPI_patch_operation_replace);
    return true;
}

/* An ARP that is added (or removed) is the attribute reqMbsArp itself */
static bool test_qos_req_patch_adds_and_removes_the_arp_at_its_attribute_name(unit_test_ctx *ctx)
{
    /* TS 29.571 V19.8.0 Table 5.9.4.19-1: "reqMbsArp | Arp | O | 0..1 | Indicates the requested allocation and retention priority. |" */
    mb_smf_sc_arp_t arp = {.priority_level = 3, .preemption_capability = ARP_PREEMPT_CAPABILITY_MAY_PREEMPT,
                           .preemption_vulnerability = ARP_PREEMPT_VULNERABILITY_PREEMPTABLE};
    mb_smf_sc_mbs_qos_req_t without_arp = {.five_qi = 5};
    mb_smf_sc_mbs_qos_req_t with_arp = {.five_qi = 5, .req_mbs_arp = &arp};

    ogs_list_t *added = _mbs_qos_req_patch_list(&without_arp, &with_arp);
    UT_SIZE_T_EQUAL(__count_patches(added), 1);
    const OpenAPI_patch_item_t *add_item = __find_patch(added, "/reqMbsArp");
    UT_PTR_NOT_NULL(add_item);
    UT_ENUM_EQUAL(add_item->op, OpenAPI_patch_operation_add);

    ogs_list_t *removed = _mbs_qos_req_patch_list(&with_arp, &without_arp);
    UT_SIZE_T_EQUAL(__count_patches(removed), 1);
    const OpenAPI_patch_item_t *remove_item = __find_patch(removed, "/reqMbsArp");
    UT_PTR_NOT_NULL(remove_item);
    UT_ENUM_EQUAL(remove_item->op, OpenAPI_patch_operation__remove);
    return true;
}

/* The 5QIs of TS 23.501 table 5.7.4-1 of the GBR and of the Delay-critical GBR resource type, and the standardized ones of the Non-GBR resource type. */
static const uint8_t gbr_5qis[] = {1, 2, 3, 4, 65, 66, 67, 71, 72, 73, 74, 75, 76};
static const uint8_t delay_critical_gbr_5qis[] = {82, 83, 84, 85, 86, 87, 88, 89, 90};
static const uint8_t non_gbr_5qis[] = {5, 6, 7, 8, 9, 10, 69, 70, 79, 80};

/* The MbsQoSReq as it is built for the request, with the averaging window of 1500 ms given for the 5QI */
static OpenAPI_mbs_qo_s_req_t *__openapi_with_window(uint8_t five_qi)
{
    uint16_t window = 1500;
    mb_smf_sc_mbs_qos_req_t qos_req = {.five_qi = five_qi, .averaging_window = &window};

    return _mbs_qos_req_to_openapi(&qos_req);
}

/*
 * The averaging window is sent for a GBR QoS flow and for a Delay-critical GBR QoS flow.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.19 Table 5.9.4.19-1, TS 23.501 V19.9.0 clauses 5.7.3.1 and 5.7.4.
 */
static bool test_qos_req_sends_the_averaging_window_for_a_gbr_5qi(unit_test_ctx *ctx)
{
    size_t i;

    /* TS 29.571 V19.8.0 Table 5.9.4.19-1: "averWindow | AverWindow | C | 0..1 | Indicates the averaging window. This attribute shall be present only for a GBR QoS flow or a Delay Critical GBR QoS flow. |" */
    /* TS 23.501 V19.9.0 Table 5.7.4-1: "1 | GBR | 20 | 100 ms (NOTE 11, NOTE 13) | 10-2 | N/A | 2000 ms | Conversational Voice" (5QIs 2, 3, 4, 65 to 67, 71 to 76 follow in the same resource type) */
    /* TS 23.501 V19.9.0 Table 5.7.4-1: "82 | Delay-critical GBR | 19 | 10 ms (NOTE 4) | 10-4 | 255 bytes | 2000 ms | Discrete Automation (see TS 22.261 [2])" (5QIs 83 to 90 follow in the same resource type) */
    for (i = 0; i < sizeof(gbr_5qis); i++) {
        OpenAPI_mbs_qo_s_req_t *model = __openapi_with_window(gbr_5qis[i]);
        UT_PTR_NOT_NULL(model);
        UT_BOOL_TRUE(model->is_aver_window);
        UT_INT_EQUAL(model->aver_window, 1500);
        OpenAPI_mbs_qo_s_req_free(model);
    }
    for (i = 0; i < sizeof(delay_critical_gbr_5qis); i++) {
        OpenAPI_mbs_qo_s_req_t *model = __openapi_with_window(delay_critical_gbr_5qis[i]);
        UT_PTR_NOT_NULL(model);
        UT_BOOL_TRUE(model->is_aver_window);
        UT_INT_EQUAL(model->aver_window, 1500);
        OpenAPI_mbs_qo_s_req_free(model);
    }
    return true;
}

/*
 * The averaging window is left out for a 5QI of the Non-GBR resource type, also when the Application Provider gave one.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.19 Table 5.9.4.19-1, TS 23.501 V19.9.0 clauses 5.7.3.1 and 5.7.4.
 */
static bool test_qos_req_leaves_the_averaging_window_out_for_a_non_gbr_5qi(unit_test_ctx *ctx)
{
    size_t i;

    /* TS 29.571 V19.8.0 Table 5.9.4.19-1: "averWindow | AverWindow | C | 0..1 | Indicates the averaging window. This attribute shall be present only for a GBR QoS flow or a Delay Critical GBR QoS flow. |" */
    /* TS 23.501 V19.9.0 clause 5.7.3.1: "Averaging window (for GBR and Delay-critical GBR resource type only);" */
    /* TS 23.501 V19.9.0 Table 5.7.4-1: "5 | Non-GBR | 10 | 100 ms (NOTE 10, NOTE 13) | 10-6 | N/A | N/A | IMS Signalling" (5QIs 6 to 10, 69, 70, 79 and 80 follow in the same resource type) */
    for (i = 0; i < sizeof(non_gbr_5qis); i++) {
        OpenAPI_mbs_qo_s_req_t *model = __openapi_with_window(non_gbr_5qis[i]);
        UT_PTR_NOT_NULL(model);
        UT_BOOL_FALSE(model->is_aver_window);
        OpenAPI_mbs_qo_s_req_free(model);
    }

    /* and so is the attribute of the JSON that the request carries */
    uint16_t window = 1500;
    mb_smf_sc_mbs_qos_req_t qos_req = {.five_qi = 5, .averaging_window = &window};
    cJSON *json = _mbs_qos_req_to_json(&qos_req);
    UT_PTR_NOT_NULL(json);
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(json, "averWindow"));
    UT_PTR_NOT_NULL(cJSON_GetObjectItemCaseSensitive(json, "5qi"));
    cJSON_Delete(json);
    return true;
}

/*
 * A 5QI that table 5.7.4-1 does not list has a resource type that the sender cannot tell, so the window that was given is kept.
 * Basis: TS 23.501 V19.9.0 clause 5.7.4.
 */
static bool test_qos_req_keeps_the_averaging_window_for_a_5qi_the_table_does_not_list(unit_test_ctx *ctx)
{
    /* TS 23.501 V19.9.0 clause 5.7.4: "Dynamically assigned 5QI values (which require a signalling of QoS characteristics as part of the QoS profile) can be used for services for which standardized 5QI values are not defined." */
    OpenAPI_mbs_qo_s_req_t *model = __openapi_with_window(130);
    UT_PTR_NOT_NULL(model);
    UT_BOOL_TRUE(model->is_aver_window);
    UT_INT_EQUAL(model->aver_window, 1500);
    OpenAPI_mbs_qo_s_req_free(model);
    return true;
}

/*
 * An update that moves the flow from a GBR 5QI to a Non-GBR one takes the averaging window the server holds away, and one that moves
 * it back adds it; a window that is not sent for either of the two is no change.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.19 Table 5.9.4.19-1.
 */
static bool test_qos_req_patch_follows_the_averaging_window_that_is_sent(unit_test_ctx *ctx)
{
    /* TS 29.571 V19.8.0 Table 5.9.4.19-1: "averWindow | AverWindow | C | 0..1 | Indicates the averaging window. This attribute shall be present only for a GBR QoS flow or a Delay Critical GBR QoS flow. |" */
    uint16_t window = 1500;
    uint16_t other_window = 900;
    mb_smf_sc_mbs_qos_req_t gbr = {.five_qi = 2, .averaging_window = &window};
    mb_smf_sc_mbs_qos_req_t non_gbr = {.five_qi = 5, .averaging_window = &window};
    mb_smf_sc_mbs_qos_req_t non_gbr_other_window = {.five_qi = 5, .averaging_window = &other_window};

    /* GBR to Non-GBR: the 5QI is replaced and the window that was sent is removed */
    ogs_list_t *to_non_gbr = _mbs_qos_req_patch_list(&gbr, &non_gbr);
    UT_SIZE_T_EQUAL(__count_patches(to_non_gbr), 2);
    const OpenAPI_patch_item_t *replace_5qi = __find_patch(to_non_gbr, "/5qi");
    UT_PTR_NOT_NULL(replace_5qi);
    UT_ENUM_EQUAL(replace_5qi->op, OpenAPI_patch_operation_replace);
    const OpenAPI_patch_item_t *remove_window = __find_patch(to_non_gbr, "/averWindow");
    UT_PTR_NOT_NULL(remove_window);
    UT_ENUM_EQUAL(remove_window->op, OpenAPI_patch_operation__remove);

    /* Non-GBR to GBR: the 5QI is replaced and the window is added */
    ogs_list_t *to_gbr = _mbs_qos_req_patch_list(&non_gbr, &gbr);
    UT_SIZE_T_EQUAL(__count_patches(to_gbr), 2);
    const OpenAPI_patch_item_t *add_window = __find_patch(to_gbr, "/averWindow");
    UT_PTR_NOT_NULL(add_window);
    UT_ENUM_EQUAL(add_window->op, OpenAPI_patch_operation_add);

    /* a different window of a Non-GBR 5QI is not sent in either state, so nothing changes */
    UT_PTR_NULL(_mbs_qos_req_patch_list(&non_gbr, &non_gbr_other_window));
    return true;
}

static const unit_test_t test_qos_req_patch_5qi_desc = {
    .name = "mbs-qos-req: the patch of 5qi names the attribute 5qi",
    .fn = test_qos_req_patch_replaces_5qi_by_its_attribute_name
};

static const unit_test_t test_qos_req_averaging_window_gbr_desc = {
    .name = "mbs-qos-req: the averaging window is sent for a GBR and a Delay-critical GBR 5QI",
    .fn = test_qos_req_sends_the_averaging_window_for_a_gbr_5qi
};

static const unit_test_t test_qos_req_averaging_window_non_gbr_desc = {
    .name = "mbs-qos-req: the averaging window is left out for a Non-GBR 5QI",
    .fn = test_qos_req_leaves_the_averaging_window_out_for_a_non_gbr_5qi
};

static const unit_test_t test_qos_req_averaging_window_unlisted_desc = {
    .name = "mbs-qos-req: the averaging window is kept for a 5QI without a listed resource type",
    .fn = test_qos_req_keeps_the_averaging_window_for_a_5qi_the_table_does_not_list
};

static const unit_test_t test_qos_req_patch_averaging_window_desc = {
    .name = "mbs-qos-req: the patch follows the averaging window that is sent",
    .fn = test_qos_req_patch_follows_the_averaging_window_that_is_sent
};

static const unit_test_t test_qos_req_patch_arp_desc = {
    .name = "mbs-qos-req: the patch of the ARP is below reqMbsArp",
    .fn = test_qos_req_patch_addresses_the_arp_by_its_attribute_name
};

static const unit_test_t test_qos_req_patch_arp_add_remove_desc = {
    .name = "mbs-qos-req: the ARP is added and removed as reqMbsArp",
    .fn = test_qos_req_patch_adds_and_removes_the_arp_at_its_attribute_name
};

__attribute__ ((constructor))
static void _init_qos_req_tests()
{
    register_unit_test(&test_qos_req_patch_5qi_desc);
    register_unit_test(&test_qos_req_patch_arp_desc);
    register_unit_test(&test_qos_req_patch_arp_add_remove_desc);
    register_unit_test(&test_qos_req_averaging_window_gbr_desc);
    register_unit_test(&test_qos_req_averaging_window_non_gbr_desc);
    register_unit_test(&test_qos_req_averaging_window_unlisted_desc);
    register_unit_test(&test_qos_req_patch_averaging_window_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
