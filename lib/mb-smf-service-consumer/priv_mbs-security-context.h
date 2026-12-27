/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2026 British Broadcasting Corporation
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#ifndef _MB_SMF_SC_PRIV_MBS_SECURITY_CONTEXT_H
#define _MB_SMF_SC_PRIV_MBS_SECURITY_CONTEXT_H

#include "macros.h"

#include "mbs-security-context.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Library internal mbs_security_context methods (protected) */
mb_smf_sc_mbs_security_context_t *_mbs_security_context_new();
void _mbs_security_context_free(mb_smf_sc_mbs_security_context_t *context);
void _mbs_security_context_copy(mb_smf_sc_mbs_security_context_t **dst, const mb_smf_sc_mbs_security_context_t *src);
bool _mbs_security_context_equal(const mb_smf_sc_mbs_security_context_t *a, const mb_smf_sc_mbs_security_context_t *b);
/* The MbsSecurityContext of the Create request and of the Update patch, `NULL` for a context without keys. */
struct OpenAPI_mbs_security_context_s *_mbs_security_context_to_openapi(const mb_smf_sc_mbs_security_context_t *context);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
#endif /* define _MB_SMF_SC_PRIV_MBS_SECURITY_CONTEXT_H */
