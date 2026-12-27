/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2026 British Broadcasting Corporation
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#ifndef _MB_SMF_MBS_SECURITY_CONTEXT_H_
#define _MB_SMF_MBS_SECURITY_CONTEXT_H_

#include <stdbool.h>
#include <stdint.h>

#include "ogs-core.h"

#include "macros.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The sizes of the values of a key information, in bytes.
 * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.13. */
#define MB_SMF_SC_MBS_KEY_DOMAIN_ID_LEN 3
#define MB_SMF_SC_MBS_MSK_ID_LEN 4
#define MB_SMF_SC_MBS_MSK_LEN 16
#define MB_SMF_SC_MBS_MTK_ID_LEN 2
#define MB_SMF_SC_MBS_MTK_LEN 16
/** The most characters that the key of the keyList of a security context has.
 * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.12. */
#define MB_SMF_SC_MBS_KEY_NAME_MAX 32

/** The key information of a multicast MBS session: an MSK and an MTK with their identifiers. */
typedef struct mb_smf_sc_mbs_key_info_s {
    ogs_lnode_t node;                                       /**< the list of key informations of the security context */
    char *name;                                             /**< the key of the keyList: unique, a valid JSON string of at most MB_SMF_SC_MBS_KEY_NAME_MAX characters */
    uint8_t key_domain_id[MB_SMF_SC_MBS_KEY_DOMAIN_ID_LEN]; /**< the Key Domain ID, MCC || MNC as TS 33.246 gives it */
    uint8_t msk_id[MB_SMF_SC_MBS_MSK_ID_LEN];               /**< the MSK ID */
    uint8_t *msk;                                           /**< the MSK, MB_SMF_SC_MBS_MSK_LEN bytes */
    ogs_time_t *msk_lifetime;                               /**< the MSK lifetime, `NULL` for none */
    uint8_t *mtk_id;                                        /**< the MTK ID, MB_SMF_SC_MBS_MTK_ID_LEN bytes, `NULL` where there is none */
    uint8_t *mtk;                                           /**< the MTK, MB_SMF_SC_MBS_MTK_LEN bytes, `NULL` where there is none */
} mb_smf_sc_mbs_key_info_t;

/** The multicast session security context of an MBS Session: the MSK and the MTK with their identifiers. */
typedef struct mb_smf_sc_mbs_security_context_s {
    ogs_list_t key_list;    /**< the mb_smf_sc_mbs_key_info_t of the context, in the order they were added */
} mb_smf_sc_mbs_security_context_t;

/** Create an empty MBS security context
 * @memberof mb_smf_sc_mbs_security_context_s
 * @static
 * @public
 *
 * Give it to a multicast MBS Session in mb_smf_sc_mbs_session_s::mbs_security_context, which then owns it. The Create request and
 * the Update request of the session carry it, and an Update is made when the context is another one.
 *
 * @return A new security context without keys.
 */
MB_SMF_CLIENT_API mb_smf_sc_mbs_security_context_t *mb_smf_sc_mbs_security_context_new();

/** Destroy an MBS security context, and the keys in it
 * @memberof mb_smf_sc_mbs_security_context_s
 * @public
 *
 * @param context The security context to destroy.
 */
MB_SMF_CLIENT_API void mb_smf_sc_mbs_security_context_delete(mb_smf_sc_mbs_security_context_t *context);

/** Add the keys of one MSK and its MTK to a security context
 * @memberof mb_smf_sc_mbs_security_context_s
 * @public
 *
 * The values are copied.
 *
 * @param context The security context.
 * @param name The key of the keyList for this key information: not empty, at most MB_SMF_SC_MBS_KEY_NAME_MAX characters, and none that is in the context already.
 * @param key_domain_id The Key Domain ID, MB_SMF_SC_MBS_KEY_DOMAIN_ID_LEN bytes.
 * @param msk_id The MSK ID, MB_SMF_SC_MBS_MSK_ID_LEN bytes.
 * @param msk The MSK, MB_SMF_SC_MBS_MSK_LEN bytes.
 * @param msk_lifetime The end of the MSK lifetime, `NULL` for none.
 * @param mtk_id The MTK ID, MB_SMF_SC_MBS_MTK_ID_LEN bytes, `NULL` where it is not available.
 * @param mtk The MTK, MB_SMF_SC_MBS_MTK_LEN bytes, `NULL` where it is not available.
 *
 * @return `true` when the key information was added.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_security_context_add_key(mb_smf_sc_mbs_security_context_t *context, const char *name,
                                                              const uint8_t *key_domain_id, const uint8_t *msk_id, const uint8_t *msk,
                                                              const ogs_time_t *msk_lifetime, const uint8_t *mtk_id, const uint8_t *mtk);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
#endif /* _MB_SMF_MBS_SECURITY_CONTEXT_H_ */
