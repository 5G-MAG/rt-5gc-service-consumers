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

static const unit_test_t test_qos_req_patch_5qi_desc = {
    .name = "mbs-qos-req: the patch of 5qi names the attribute 5qi",
    .fn = test_qos_req_patch_replaces_5qi_by_its_attribute_name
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
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
