/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2026 British Broadcasting Corporation
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#include <string.h>

#include "ogs-core.h"
#include "ogs-crypt.h"
#include "ogs-sbi.h"
#include "openapi/model/mbs_key_info.h"
#include "openapi/model/mbs_security_context.h"

#include "macros.h"

#include "mbs-security-context.h"
#include "priv_mbs-security-context.h"

/* The characters of a JSON string: the bytes that do not continue a UTF-8 sequence */
static size_t __json_string_length(const char *text)
{
    size_t n = 0;

    for (; *text; text++) {
        if (((unsigned char)*text & 0xC0) != 0x80) n++;
    }
    return n;
}

static uint8_t *__dup_bytes(const uint8_t *bytes, size_t len)
{
    uint8_t *copy;

    if (!bytes) return NULL;
    copy = (uint8_t*)ogs_malloc(len);
    if (copy) memcpy(copy, bytes, len);
    return copy;
}

static bool __bytes_equal(const uint8_t *a, const uint8_t *b, size_t len)
{
    if (!a != !b) return false;
    return !a || memcmp(a, b, len) == 0;
}

static void __key_info_free(mb_smf_sc_mbs_key_info_t *key)
{
    if (!key) return;
    if (key->name) ogs_free(key->name);
    if (key->msk) {
        /* the key material is not left in memory that is freed */
        memset(key->msk, 0, MB_SMF_SC_MBS_MSK_LEN);
        ogs_free(key->msk);
    }
    if (key->mtk) {
        memset(key->mtk, 0, MB_SMF_SC_MBS_MTK_LEN);
        ogs_free(key->mtk);
    }
    if (key->msk_lifetime) ogs_free(key->msk_lifetime);
    if (key->mtk_id) ogs_free(key->mtk_id);
    ogs_free(key);
}

/* Base64 of the bytes, a newly allocated string, or NULL */
static char *__base64(const uint8_t *bytes, size_t len)
{
    int size = ogs_base64_encoded_size(len);
    char *out;

    if (!bytes || size <= 0) return NULL;
    out = (char*)ogs_calloc(1, size);
    if (!out) return NULL;
    if (ogs_base64_encode_from_buffer(out, size, bytes, len) <= 0) {
        ogs_free(out);
        return NULL;
    }
    return out;
}

/* mb_smf_sc_mbs_security_context Type functions */

MB_SMF_CLIENT_API mb_smf_sc_mbs_security_context_t *mb_smf_sc_mbs_security_context_new()
{
    return _mbs_security_context_new();
}

MB_SMF_CLIENT_API void mb_smf_sc_mbs_security_context_delete(mb_smf_sc_mbs_security_context_t *context)
{
    _mbs_security_context_free(context);
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_security_context_add_key(mb_smf_sc_mbs_security_context_t *context, const char *name,
                                                              const uint8_t *key_domain_id, const uint8_t *msk_id, const uint8_t *msk,
                                                              const ogs_time_t *msk_lifetime, const uint8_t *mtk_id, const uint8_t *mtk)
{
    mb_smf_sc_mbs_key_info_t *key, *existing;

    if (!context || !name || !key_domain_id || !msk_id || !msk) return false;

    /* The key of the keyList is a unique valid JSON string of at most 32 characters.
     * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.12. */
    if (!*name || __json_string_length(name) > MB_SMF_SC_MBS_KEY_NAME_MAX) return false;
    ogs_list_for_each(&context->key_list, existing) {
        if (strcmp(existing->name, name) == 0) return false;
    }

    key = (mb_smf_sc_mbs_key_info_t*)ogs_calloc(1, sizeof(*key));
    if (!key) return false;
    key->name = ogs_strdup(name);
    memcpy(key->key_domain_id, key_domain_id, sizeof(key->key_domain_id));
    memcpy(key->msk_id, msk_id, sizeof(key->msk_id));
    key->msk = __dup_bytes(msk, MB_SMF_SC_MBS_MSK_LEN);
    if (msk_lifetime) {
        key->msk_lifetime = (ogs_time_t*)ogs_malloc(sizeof(ogs_time_t));
        if (key->msk_lifetime) *key->msk_lifetime = *msk_lifetime;
    }
    key->mtk_id = __dup_bytes(mtk_id, MB_SMF_SC_MBS_MTK_ID_LEN);
    key->mtk = __dup_bytes(mtk, MB_SMF_SC_MBS_MTK_LEN);
    ogs_list_add(&context->key_list, &key->node);
    return true;
}

/* Library internal mbs_security_context methods (protected) */
mb_smf_sc_mbs_security_context_t *_mbs_security_context_new()
{
    return (mb_smf_sc_mbs_security_context_t*)ogs_calloc(1, sizeof(mb_smf_sc_mbs_security_context_t));
}

void _mbs_security_context_free(mb_smf_sc_mbs_security_context_t *context)
{
    mb_smf_sc_mbs_key_info_t *key, *next;

    if (!context) return;
    ogs_list_for_each_safe(&context->key_list, next, key) {
        ogs_list_remove(&context->key_list, &key->node);
        __key_info_free(key);
    }
    ogs_free(context);
}

void _mbs_security_context_copy(mb_smf_sc_mbs_security_context_t **dst, const mb_smf_sc_mbs_security_context_t *src)
{
    mb_smf_sc_mbs_key_info_t *key;

    if (*dst) {
        _mbs_security_context_free(*dst);
        *dst = NULL;
    }
    if (!src) return;

    *dst = _mbs_security_context_new();
    ogs_list_for_each(&src->key_list, key) {
        mb_smf_sc_mbs_security_context_add_key(*dst, key->name, key->key_domain_id, key->msk_id, key->msk, key->msk_lifetime, key->mtk_id, key->mtk);
    }
}

bool _mbs_security_context_equal(const mb_smf_sc_mbs_security_context_t *a, const mb_smf_sc_mbs_security_context_t *b)
{
    const mb_smf_sc_mbs_key_info_t *ka, *kb;

    if (a == b) return true;
    if (!a || !b) return false;
    if (ogs_list_count(&a->key_list) != ogs_list_count(&b->key_list)) return false;

    kb = ogs_list_first(&b->key_list);
    ogs_list_for_each(&a->key_list, ka) {
        if (strcmp(ka->name, kb->name)) return false;
        if (memcmp(ka->key_domain_id, kb->key_domain_id, sizeof(ka->key_domain_id))) return false;
        if (memcmp(ka->msk_id, kb->msk_id, sizeof(ka->msk_id))) return false;
        if (!__bytes_equal(ka->msk, kb->msk, MB_SMF_SC_MBS_MSK_LEN)) return false;
        if (!ka->msk_lifetime != !kb->msk_lifetime) return false;
        if (ka->msk_lifetime && *ka->msk_lifetime != *kb->msk_lifetime) return false;
        if (!__bytes_equal(ka->mtk_id, kb->mtk_id, MB_SMF_SC_MBS_MTK_ID_LEN)) return false;
        if (!__bytes_equal(ka->mtk, kb->mtk, MB_SMF_SC_MBS_MTK_LEN)) return false;
        kb = ogs_list_next(kb);
    }
    return true;
}

struct OpenAPI_mbs_security_context_s *_mbs_security_context_to_openapi(const mb_smf_sc_mbs_security_context_t *context)
{
    OpenAPI_list_t *key_list;
    mb_smf_sc_mbs_key_info_t *key;

    if (!context || ogs_list_count(&context->key_list) == 0) return NULL;

    key_list = OpenAPI_list_create();
    ogs_list_for_each(&context->key_list, key) {
        /* The MSK and the MTK are present where the sender has them, as the Base64 of their bytes; the OpenAPI names the identifiers mskId and mtkId.
         * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.13. */
        OpenAPI_mbs_key_info_t *info = OpenAPI_mbs_key_info_create(
            __base64(key->key_domain_id, sizeof(key->key_domain_id)),
            __base64(key->msk_id, sizeof(key->msk_id)),
            __base64(key->msk, MB_SMF_SC_MBS_MSK_LEN),
            key->msk_lifetime ? ogs_sbi_gmtime_string(*key->msk_lifetime) : NULL,
            __base64(key->mtk_id, MB_SMF_SC_MBS_MTK_ID_LEN),
            __base64(key->mtk, MB_SMF_SC_MBS_MTK_LEN));
        OpenAPI_list_add(key_list, OpenAPI_map_create(ogs_strdup(key->name), info));
    }
    return OpenAPI_mbs_security_context_create(key_list);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
