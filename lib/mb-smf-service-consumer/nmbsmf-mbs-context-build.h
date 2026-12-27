#ifndef _MB_SMF_SC_NMBSMF_MBS_CONTEXT_BUILD_H_
#define _MB_SMF_SC_NMBSMF_MBS_CONTEXT_BUILD_H_
/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#include "ogs-sbi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The NF Instance ID of this consumer, NULL if it has none (the requests need it) */
const char *_nmbsmf_mbs_context_nf_instance_id(void);

/* Builders for ogs_sbi_xact_add(): context is the _priv_mbs_context_t, data the parameters of the request, if it has any */
ogs_sbi_request_t *_nmbsmf_mbs_context_build_update(void *context, void *data);        /* data: _priv_mbs_context_update_params_t */
ogs_sbi_request_t *_nmbsmf_mbs_context_build_subscribe(void *context, void *data);
ogs_sbi_request_t *_nmbsmf_mbs_context_build_modify(void *context, void *data);        /* data: _priv_mbs_context_modify_params_t */
ogs_sbi_request_t *_nmbsmf_mbs_context_build_unsubscribe(void *context, void *data);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* _MB_SMF_SC_NMBSMF_MBS_CONTEXT_BUILD_H_ */
