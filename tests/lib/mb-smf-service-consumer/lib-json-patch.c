/*
 * Unit tests of the JSON Patch helpers (PatchItem of TS 29.571 clause 5.2.4.3), run by the
 * mb-smf-sc unit test harness.
 */
#include "json-patch.c"

#include <string.h>

#include "unit-test.h"

/*
 * A patch that removes an element has no value, so copying it below a prefix must not need one.
 * Basis: TS 29.571 V19.8.0 clause 5.2.4.3, Table 5.2.4.3-1.
 */
static bool test_json_patch_copy_with_prefix_keeps_a_remove_without_value(unit_test_ctx *ctx)
{
    /* TS 29.571 V19.8.0 Table 5.2.4.3-1: “It shall be present if the patch operation is "add", "replace" or "test".” */
    _json_patch_t *remove = _json_patch_new(OpenAPI_patch_operation__remove, "/", NULL);
    UT_PTR_NOT_NULL(remove);
    UT_PTR_NULL(remove->item->value);

    _json_patch_t *copy = _json_patch_new_copy_with_prefix(remove, "/reqMbsArp");

    UT_PTR_NOT_NULL(copy);
    UT_ENUM_EQUAL(copy->item->op, OpenAPI_patch_operation__remove);
    UT_STR_EQUAL(copy->item->path, "/reqMbsArp");
    UT_PTR_NULL(copy->item->value);
    return true;
}

static const unit_test_t test_json_patch_copy_remove_desc = {
    .name = "json-patch: a remove patch without a value is copied below a prefix",
    .fn = test_json_patch_copy_with_prefix_keeps_a_remove_without_value
};

__attribute__ ((constructor))
static void _init_json_patch_tests()
{
    register_unit_test(&test_json_patch_copy_remove_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
