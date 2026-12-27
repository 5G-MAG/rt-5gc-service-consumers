#ifndef MB_SMF_CLIENT_MBS_AREA_SELECT_H
#define MB_SMF_CLIENT_MBS_AREA_SELECT_H
/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The choice of the MB-SMF for an MBS Session by its MBS service area: the MB-SMF that is chosen has to cover the whole
 * MBS service area with its MB-SMF service area, and an area that no single MB-SMF covers is refused.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ogs-sbi.h"

#include "mbs-service-area.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The outcome of the choice of an MB-SMF for an MBS service area */
typedef enum _mbs_area_select_e {
    MBS_AREA_SELECT_ONE,           /**< One MB-SMF covers the whole area, it is the one chosen */
    MBS_AREA_SELECT_TOO_LARGE,     /**< Every TAI of the area is served by an MB-SMF, but no single MB-SMF covers all of them */
    MBS_AREA_SELECT_NOT_SUPPORTED  /**< A TAI of the area is served by none of the MB-SMFs */
} _mbs_area_select_e;

/** The distinct TAIs of an MBS service area, those listed and those of the cell lists
 *
 * @param area The MBS service area, may be `NULL`.
 * @param[out] tais The TAIs in an array that the caller frees with ogs_free(), `NULL` when there are none.
 * @return The number of TAIs.
 */
size_t _mbs_service_area_collect_tais(const mb_smf_sc_mbs_service_area_t *area, ogs_5gs_tai_t **tais);

/** Whether a candidate MB-SMF serves a TAI, as its MB-SMF service area tells */
typedef bool (*_mbs_area_serves_f)(const void *candidate, const ogs_5gs_tai_t *tai);

/** Choose the MB-SMF whose MB-SMF service area covers every TAI of the MBS service area
 *
 * @param tais The TAIs of the MBS service area.
 * @param num_tais The number of @p tais.
 * @param candidates The candidate MB-SMFs, as @p serves takes them.
 * @param num_candidates The number of candidates.
 * @param serves Tells whether a candidate serves a TAI.
 * @param[out] chosen The index of the first candidate that covers the area, set for MBS_AREA_SELECT_ONE.
 * @return The outcome.
 */
_mbs_area_select_e _mbs_area_select(const ogs_5gs_tai_t *tais, size_t num_tais, const void *const *candidates, size_t num_candidates,
                                    _mbs_area_serves_f serves, size_t *chosen);

/** Divide the TAIs of an MBS service area into groups that one MB-SMF serves each
 *
 * Greedy: the candidate that serves the most of the TAIs that are not in a group yet makes the next group, until no candidate serves any
 * of the rest.
 *
 * @param tais The TAIs of the MBS service area.
 * @param num_tais The number of @p tais.
 * @param candidates The candidate MB-SMFs, as @p serves takes them.
 * @param num_candidates The number of candidates.
 * @param serves Tells whether a candidate serves a TAI.
 * @param[out] group_of For each TAI of @p tais (an array of @p num_tais), the index of its group, `SIZE_MAX` when no candidate serves it.
 * @return The number of groups.
 */
size_t _mbs_area_group_tais(const ogs_5gs_tai_t *tais, size_t num_tais, const void *const *candidates, size_t num_candidates,
                            _mbs_area_serves_f serves, size_t *group_of);

/** The groups of an MBS service area as MBS service areas: each TAI and each cell list entry of @p area goes to the group of its TAI
 * (those that no group holds are left out), and the NR NTN intended service areas, which only restrict the union, go to every group.
 *
 * @param area The MBS service area.
 * @param tais The TAIs of @p area as _mbs_service_area_collect_tais() gave them.
 * @param num_tais The number of @p tais.
 * @param group_of The group of each TAI of @p tais, as _mbs_area_group_tais() gave them.
 * @param num_groups The number of groups.
 * @return The groups, to be freed with _mbs_area_groups_free(); `NULL` when there is no group.
 */
mb_smf_sc_mbs_service_area_groups_t *_mbs_area_groups_build(const mb_smf_sc_mbs_service_area_t *area, const ogs_5gs_tai_t *tais, size_t num_tais,
                                                            const size_t *group_of, size_t num_groups);

/** Free the groups of an MBS service area (`NULL` is accepted) */
void _mbs_area_groups_free(mb_smf_sc_mbs_service_area_groups_t *groups);

/** The handling of the NRF's answer to the discovery of the MB-SMF (like _nnrf_disc_handle()) for a request whose MB-SMF has to cover the
 * MBS service @p area with its MB-SMF service area: the MB-SMF among the candidates of the discovery that does is the one that the request
 * goes to. When none does the request is not sent, and @p outcome says whether the area is too large for a single MB-SMF or not supported
 * (it is left alone for any other failure). For an area that is too large, @p groups (when it is not `NULL`) is set to the groups of the
 * area that the candidates serve one each, to be freed with _mbs_area_groups_free(); it is left alone otherwise.
 */
int _nnrf_disc_handle_for_area(ogs_sbi_xact_t *xact, ogs_sbi_message_t *message, ogs_sbi_response_t *response,
                               const mb_smf_sc_mbs_service_area_t *area, _mbs_area_select_e *outcome,
                               mb_smf_sc_mbs_service_area_groups_t **groups);

/** Prepare the discovery of the MB-SMF of a create for an MBS service area of @p num_tais TAIs, in @p option.
 *
 * When the library reads the answer of the NRF itself it is left as it is (the MB-SMF is chosen among all those returned, see
 * _nnrf_disc_handle_for_area()) and `true` is returned, for the discovery to be made by ogs_sbi_discover_only(). Otherwise (no NRF, or the
 * discovery is delegated to an SCP, whose answer the library does not see) the discovery asks for the MB-SMF that serves the first TAI of
 * the area, and `false` is returned.
 */
bool _mbs_area_prepare_discovery(ogs_sbi_discovery_option_t *option, const ogs_5gs_tai_t *tais, size_t num_tais);

/** The MBS service area that the MB-SMF of the request of @p xact has to cover: the @p area of a create (a POST on the collection of
 * MBS Sessions) that holds a TAI and whose discovery asks for no single TAI; `NULL` for any other request. */
const mb_smf_sc_mbs_service_area_t *_mbs_area_for_selection(const ogs_sbi_xact_t *xact, const mb_smf_sc_mbs_service_area_t *area);

/** The problem details of the refusal of an area, as they go to the consumer in place of those of an MB-SMF: a 403 with the cause of
 * @p outcome; `NULL` for MBS_AREA_SELECT_ONE. The caller frees it with OpenAPI_problem_details_free(). */
OpenAPI_problem_details_t *_mbs_area_refusal(_mbs_area_select_e outcome);

/** The cause of the problem details that the refusal of an area carries */
const char *_mbs_area_select_cause(_mbs_area_select_e outcome);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* MB_SMF_CLIENT_MBS_AREA_SELECT_H */
