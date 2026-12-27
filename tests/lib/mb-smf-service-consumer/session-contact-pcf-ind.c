/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The indication that the PCF has to be contacted, in the Update that a consumer of the MB-SMF sends after it changed the MBS
 * service information with the PCF, on the library sources as they are.
 * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.3.1.
 * Baseline: TS 29.532 V19.3.0
 */
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "context.h"
#include "json-patch.h"
#include "priv_mbs-session.h"
#include "nmbsmf-mbs-session-handle.h"

#include "real-session-seams.h"
#include "unit-test.h"

static void __free_patches(ogs_list_t *patches)
{
    _json_patch_t *next, *patch;
    if (!patches) return;
    ogs_list_for_each_safe(patches, next, patch) {
        ogs_list_remove(patches, patch);
        OpenAPI_patch_item_free(patch->item);
        ogs_free(patch);
    }
    ogs_free(patches);
}

/*
 * Case 91256aca94e1: the indication that the PCF has to be contacted belongs to the update that carries it. The Update that
 * follows one with the indication carries it again where the consumer sets it again, and does not where it does not: the
 * library takes the indication as given once, not as a state of the session.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.3.1: “If the "indication that the PCF has to be contacted" shall be conveyed in the update request as defined in 3GPP TS 23.247 [14], the NF service consumer shall include the corresponding "contactPcfInd" attribute within the set of requested modifications.”
 */
static bool test_contact_pcf_ind_is_given_once(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    ogs_sbi_message_t message;
    ogs_sbi_response_t response;
    ogs_list_t *patches;
    _json_patch_t *patch;

    memset(&message, 0, sizeof(message));
    memset(&response, 0, sizeof(response));
    message.res_status = OGS_SBI_HTTP_STATUS_NO_CONTENT;
    _mbs_session_public_copy(&session->previous_session, &session->session);

    /* the first update: given */
    session->session.contact_pcf_ind = true;
    patches = _mbs_session_public_patch_list(session->previous_session, &session->session);
    UT_PTR_NOT_NULL(patches);
    UT_SIZE_T_EQUAL(ogs_list_count(patches), 1);
    patch = ogs_list_first(patches);
    UT_STR_EQUAL(patch->item->path, "/contactPcfInd");
    __free_patches(patches);

    /* the MB-SMF accepted it: it is spent */
    _nmbsmf_mbs_session_patch_response(session, &message, &response);
    UT_BOOL_FALSE(session->session.contact_pcf_ind);
    UT_BOOL_FALSE(session->previous_session->contact_pcf_ind);
    UT_PTR_NULL(_mbs_session_public_patch_list(session->previous_session, &session->session));

    /* the next update that gives it again carries it again */
    session->session.contact_pcf_ind = true;
    patches = _mbs_session_public_patch_list(session->previous_session, &session->session);
    UT_PTR_NOT_NULL(patches);
    UT_SIZE_T_EQUAL(ogs_list_count(patches), 1);
    __free_patches(patches);

    _mbs_session_delete(session);
    return true;
}

static const unit_test_t test_contact_pcf_ind_is_given_once_desc = {
    .name = "nmbsmf-mbs-session: the indication that the PCF has to be contacted is given with one update only",
    .fn = test_contact_pcf_ind_is_given_once
};


__attribute__ ((constructor))
static void _init_session_contact_pcf_ind_tests()
{
    register_unit_test(&test_contact_pcf_ind_is_given_once_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
