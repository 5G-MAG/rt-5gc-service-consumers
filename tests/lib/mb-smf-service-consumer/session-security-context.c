/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The multicast session security context of an MBS Session (MSK and MTK with their identifiers) in the Create request and
 * in the Update of Nmbsmf_MBSSession, run on the library sources as they are.
 * Basis: 3GPP TS 29.532 V19.3.0, clauses 5.3.2.2.1 and 5.3.2.3.1.
 * Baseline: TS 29.532 V19.3.0, TS 29.571 V19.8.0
 */
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/patch_item.h"

#include "json-patch.h"
#include "mbs-security-context.h"
#include "priv_mbs-security-context.h"
#include "priv_mbs-session.h"
#include "nmbsmf-mbs-session-build.h"

#include "real-session-seams.h"
#include "unit-test.h"

static const uint8_t UT_DOMAIN[3] = { 0x21, 0x43, 0x65 };
static const uint8_t UT_MSK_ID[4] = { 0x00, 0x01, 0x00, 0x02 };
static const uint8_t UT_MSK[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
static const uint8_t UT_MTK_ID[2] = { 0x00, 0x05 };
static const uint8_t UT_MTK[16] = { 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF };
static const uint8_t UT_MSK_2[16] = { 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31 };
static const uint8_t UT_MSK_ID_2[4] = { 0x00, 0x01, 0x00, 0x03 };

static cJSON *__create_request_json(_priv_mbs_session_t *session)
{
    ogs_sbi_request_t *req = _nmbsmf_mbs_session_build_create((void*)session, NULL);
    if (!req) return NULL;
    cJSON *json = cJSON_Parse(req->http.content);
    ogs_sbi_request_free(req);
    return json;
}

static void __free_patches(ogs_list_t *patches)
{
    if (!patches) return;
    _json_patch_t *next, *patch;
    ogs_list_for_each_safe(patches, next, patch) {
        ogs_list_remove(patches, patch);
        OpenAPI_patch_item_free(patch->item);
        ogs_free(patch);
    }
    ogs_free(patches);
}

static mb_smf_sc_mbs_security_context_t *__context(const uint8_t *msk_id, const uint8_t *msk, bool with_mtk)
{
    mb_smf_sc_mbs_security_context_t *context = mb_smf_sc_mbs_security_context_new();
    if (!context) return NULL;
    if (!mb_smf_sc_mbs_security_context_add_key(context, "msk-1", UT_DOMAIN, msk_id, msk, NULL, with_mtk ? UT_MTK_ID : NULL, with_mtk ? UT_MTK : NULL)) {
        mb_smf_sc_mbs_security_context_delete(context);
        return NULL;
    }
    return context;
}

/*
 * The Create request of a multicast MBS Session carries the multicast session security context: each key information of
 * the keyList holds the Key Domain ID, the MSK ID, the MSK and, where there is one, the MTK ID and the MTK, as the Base64
 * of their bytes, under the names that the OpenAPI gives them (mskId and mtkId).
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.2.1: “- if security protection is applied, the multicast session security context containing MBS Service Key (MSK), MBS Traffic Key (MTK) and the corresponding key IDs.”
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.13: “MSK ID as defined in TS 33.246 [45]. It shall be encoded as a string with format "byte" as defined in OpenAPI Specification [3], i.e. base64-encoded characters, representing the MSK ID (encoded in 4 bytes).”
 */
static bool test_create_request_carries_security_context(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.mbs_security_context = __context(UT_MSK_ID, UT_MSK, true);
    UT_PTR_NOT_NULL(session->session.mbs_security_context);

    cJSON *json = __create_request_json(session);
    UT_PTR_NOT_NULL(json);
    cJSON *mbs_session = cJSON_GetObjectItemCaseSensitive(json, "mbsSession");
    UT_PTR_NOT_NULL(mbs_session);
    cJSON *security = cJSON_GetObjectItemCaseSensitive(mbs_session, "mbsSecurityContext");
    UT_PTR_NOT_NULL(security);
    cJSON *key = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(security, "keyList"), "msk-1");
    UT_PTR_NOT_NULL(key);
    UT_STR_EQUAL(cJSON_GetObjectItemCaseSensitive(key, "keyDomainId")->valuestring, "IUNl");
    UT_STR_EQUAL(cJSON_GetObjectItemCaseSensitive(key, "mskId")->valuestring, "AAEAAg==");
    UT_STR_EQUAL(cJSON_GetObjectItemCaseSensitive(key, "msk")->valuestring, "AAECAwQFBgcICQoLDA0ODw==");
    UT_STR_EQUAL(cJSON_GetObjectItemCaseSensitive(key, "mtkId")->valuestring, "AAU=");
    UT_STR_EQUAL(cJSON_GetObjectItemCaseSensitive(key, "mtk")->valuestring, "oKGio6SlpqeoqaqrrK2urw==");
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(key, "mskLifetime"));
    cJSON_Delete(json);
    _mbs_session_delete(session);
    return true;
}

/*
 * The MTK and the MTK ID are present where they are available, and so only then: a key information with the MSK alone
 * carries neither; and the MSK lifetime, which is optional, is given in the form of a DateTime.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.13: “MTK as defined in TS 33.246 [45]. Shall be present if available.”
 */
static bool test_create_request_security_context_optional_values(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    ogs_time_t lifetime = ogs_time_from_sec(1767225600);
    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.mbs_security_context = mb_smf_sc_mbs_security_context_new();
    UT_BOOL_TRUE(mb_smf_sc_mbs_security_context_add_key(session->session.mbs_security_context, "k", UT_DOMAIN, UT_MSK_ID, UT_MSK, &lifetime, NULL, NULL));

    cJSON *json = __create_request_json(session);
    UT_PTR_NOT_NULL(json);
    cJSON *key = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(
                     cJSON_GetObjectItemCaseSensitive(json, "mbsSession"), "mbsSecurityContext"), "keyList"), "k");
    UT_PTR_NOT_NULL(key);
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(key, "mtkId"));
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(key, "mtk"));
    cJSON *lifetime_json = cJSON_GetObjectItemCaseSensitive(key, "mskLifetime");
    UT_PTR_NOT_NULL(lifetime_json);
    UT_BOOL_TRUE(cJSON_IsString(lifetime_json));
    UT_BOOL_TRUE(strncmp(lifetime_json->valuestring, "2026-01-01T00:00:00", 19) == 0);
    cJSON_Delete(json);
    _mbs_session_delete(session);
    return true;
}

/*
 * A broadcast MBS Session has no security context to give: the Create request of one does not carry it, whatever the
 * application set, and neither does the Create request of a multicast session that has none.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.2.1: “- if security protection is applied, the multicast session security context containing MBS Service Key (MSK), MBS Traffic Key (MTK) and the corresponding key IDs.”
 */
static bool test_create_request_security_context_multicast_only(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_BROADCAST;
    session->session.mbs_security_context = __context(UT_MSK_ID, UT_MSK, true);

    cJSON *json = __create_request_json(session);
    UT_PTR_NOT_NULL(json);
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(json, "mbsSession"), "mbsSecurityContext"));
    cJSON_Delete(json);

    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    mb_smf_sc_mbs_security_context_delete(session->session.mbs_security_context);
    session->session.mbs_security_context = NULL;
    json = __create_request_json(session);
    UT_PTR_NOT_NULL(json);
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(json, "mbsSession"), "mbsSecurityContext"));
    cJSON_Delete(json);

    _mbs_session_delete(session);
    return true;
}

/*
 * The keyList is a map with a key that is unique, not empty and of at most 32 characters, and a key information has
 * the Key Domain ID, the MSK ID and the MSK.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.12: “The key of the map shall be a (unique) valid JSON string per clause 7 of IETF RFC 8259 [78], with a maximum of 32 characters”
 */
static bool test_security_context_key_names(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_security_context_t *context = mb_smf_sc_mbs_security_context_new();
    UT_PTR_NOT_NULL(context);

    /* 32 characters are allowed, 33 are not */
    UT_BOOL_TRUE(mb_smf_sc_mbs_security_context_add_key(context, "abcdefghijklmnopqrstuvwxyz012345", UT_DOMAIN, UT_MSK_ID, UT_MSK, NULL, NULL, NULL));
    UT_BOOL_FALSE(mb_smf_sc_mbs_security_context_add_key(context, "abcdefghijklmnopqrstuvwxyz0123456", UT_DOMAIN, UT_MSK_ID, UT_MSK, NULL, NULL, NULL));
    /* the characters of a JSON string are counted, not the bytes: sixteen two byte characters are 16 characters */
    UT_BOOL_TRUE(mb_smf_sc_mbs_security_context_add_key(context, "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9",
                                                        UT_DOMAIN, UT_MSK_ID_2, UT_MSK_2, NULL, NULL, NULL));
    /* unique */
    UT_BOOL_FALSE(mb_smf_sc_mbs_security_context_add_key(context, "abcdefghijklmnopqrstuvwxyz012345", UT_DOMAIN, UT_MSK_ID_2, UT_MSK_2, NULL, NULL, NULL));
    /* not empty */
    UT_BOOL_FALSE(mb_smf_sc_mbs_security_context_add_key(context, "", UT_DOMAIN, UT_MSK_ID_2, UT_MSK_2, NULL, NULL, NULL));
    /* the Key Domain ID, the MSK ID and the MSK are given */
    UT_BOOL_FALSE(mb_smf_sc_mbs_security_context_add_key(context, "a", NULL, UT_MSK_ID_2, UT_MSK_2, NULL, NULL, NULL));
    UT_BOOL_FALSE(mb_smf_sc_mbs_security_context_add_key(context, "b", UT_DOMAIN, NULL, UT_MSK_2, NULL, NULL, NULL));
    UT_BOOL_FALSE(mb_smf_sc_mbs_security_context_add_key(context, "c", UT_DOMAIN, UT_MSK_ID_2, NULL, NULL, NULL, NULL));
    UT_SIZE_T_EQUAL(ogs_list_count(&context->key_list), 2);

    mb_smf_sc_mbs_security_context_delete(context);
    return true;
}

/* The copy that the session keeps as the version the MB-SMF accepted holds its own keys, and equals the context it was made from. */
static bool test_security_context_copy_and_equal(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_security_context_t *context = __context(UT_MSK_ID, UT_MSK, true);
    mb_smf_sc_mbs_security_context_t *copy = NULL;
    UT_PTR_NOT_NULL(context);

    _mbs_security_context_copy(&copy, context);
    UT_PTR_NOT_NULL(copy);
    UT_BOOL_TRUE(copy != context);
    UT_BOOL_TRUE(_mbs_security_context_equal(copy, context));
    mb_smf_sc_mbs_key_info_t *a = ogs_list_first(&context->key_list);
    mb_smf_sc_mbs_key_info_t *b = ogs_list_first(&copy->key_list);
    UT_BOOL_TRUE(a->msk != b->msk && a->mtk != b->mtk && a->name != b->name);

    /* another MSK is another context */
    mb_smf_sc_mbs_security_context_t *other = __context(UT_MSK_ID_2, UT_MSK_2, true);
    UT_BOOL_FALSE(_mbs_security_context_equal(copy, other));
    /* the same MSK with another MTK is another one too */
    mb_smf_sc_mbs_security_context_t *without_mtk = __context(UT_MSK_ID, UT_MSK, false);
    UT_BOOL_FALSE(_mbs_security_context_equal(copy, without_mtk));
    UT_BOOL_FALSE(_mbs_security_context_equal(copy, NULL));
    UT_BOOL_TRUE(_mbs_security_context_equal(NULL, NULL));

    /* a copy of nothing is nothing */
    _mbs_security_context_copy(&copy, NULL);
    UT_PTR_NULL(copy);

    mb_smf_sc_mbs_security_context_delete(without_mtk);
    mb_smf_sc_mbs_security_context_delete(other);
    mb_smf_sc_mbs_security_context_delete(context);
    return true;
}

/*
 * An Update of a multicast MBS Session gives the MB-SMF the updated multicast session security context, as a whole: it
 * is added where there was none, replaced where the MSK or the MTK changed, removed when it is taken away, and nothing is
 * sent while it is the same.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.3.1: “- if security protection is applied, the multicast session security context containing MBS Service Key (MSK), MBS Traffic Key (MTK) and the corresponding key IDs.”
 */
static bool test_update_security_context(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_session_t a = { .service_type = MBS_SERVICE_TYPE_MULTICAST };
    mb_smf_sc_mbs_session_t b = a;
    mb_smf_sc_mbs_security_context_t *first = __context(UT_MSK_ID, UT_MSK, true);
    mb_smf_sc_mbs_security_context_t *second = __context(UT_MSK_ID_2, UT_MSK_2, true);
    UT_PTR_NOT_NULL(first);
    UT_PTR_NOT_NULL(second);

    /* nothing changed */
    UT_BOOL_TRUE(_mbs_session_public_equal(&a, &b));
    UT_PTR_NULL(_mbs_session_public_patch_list(&a, &b));

    /* given where there was none: add */
    b.mbs_security_context = first;
    UT_BOOL_FALSE(_mbs_session_public_equal(&a, &b));
    ogs_list_t *patches = _mbs_session_public_patch_list(&a, &b);
    UT_PTR_NOT_NULL(patches);
    UT_SIZE_T_EQUAL(ogs_list_count(patches), 1);
    _json_patch_t *patch = ogs_list_first(patches);
    UT_ENUM_EQUAL(patch->item->op, OpenAPI_patch_operation_add);
    UT_STR_EQUAL(patch->item->path, "/mbsSecurityContext");
    UT_PTR_NOT_NULL(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(patch->item->value->json, "keyList"), "msk-1"));
    __free_patches(patches);

    /* the same context, in another object: nothing */
    a.mbs_security_context = first;
    mb_smf_sc_mbs_security_context_t *same = __context(UT_MSK_ID, UT_MSK, true);
    b.mbs_security_context = same;
    UT_BOOL_TRUE(_mbs_session_public_equal(&a, &b));
    UT_PTR_NULL(_mbs_session_public_patch_list(&a, &b));

    /* another MSK: replace, with the whole context */
    b.mbs_security_context = second;
    patches = _mbs_session_public_patch_list(&a, &b);
    UT_PTR_NOT_NULL(patches);
    UT_SIZE_T_EQUAL(ogs_list_count(patches), 1);
    patch = ogs_list_first(patches);
    UT_ENUM_EQUAL(patch->item->op, OpenAPI_patch_operation_replace);
    UT_STR_EQUAL(patch->item->path, "/mbsSecurityContext");
    cJSON *key = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(patch->item->value->json, "keyList"), "msk-1");
    UT_PTR_NOT_NULL(key);
    UT_STR_EQUAL(cJSON_GetObjectItemCaseSensitive(key, "mskId")->valuestring, "AAEAAw==");
    __free_patches(patches);

    /* taken away: remove */
    b.mbs_security_context = NULL;
    patches = _mbs_session_public_patch_list(&a, &b);
    UT_PTR_NOT_NULL(patches);
    UT_SIZE_T_EQUAL(ogs_list_count(patches), 1);
    patch = ogs_list_first(patches);
    UT_ENUM_EQUAL(patch->item->op, OpenAPI_patch_operation__remove);
    UT_STR_EQUAL(patch->item->path, "/mbsSecurityContext");
    __free_patches(patches);

    /* a broadcast session has none to modify */
    a.service_type = b.service_type = MBS_SERVICE_TYPE_BROADCAST;
    b.mbs_security_context = second;
    UT_PTR_NULL(_mbs_session_public_patch_list(&a, &b));

    mb_smf_sc_mbs_security_context_delete(same);
    mb_smf_sc_mbs_security_context_delete(second);
    mb_smf_sc_mbs_security_context_delete(first);
    return true;
}

static const unit_test_t test_create_request_carries_security_context_desc = {
    .name = "nmbsmf-mbs-session: the Create request of a multicast MBS Session carries the multicast session security context",
    .fn = test_create_request_carries_security_context
};

static const unit_test_t test_create_request_security_context_optional_values_desc = {
    .name = "nmbsmf-mbs-session: the MTK and its ID are in the security context where available, and the MSK lifetime where given",
    .fn = test_create_request_security_context_optional_values
};

static const unit_test_t test_create_request_security_context_multicast_only_desc = {
    .name = "nmbsmf-mbs-session: the security context is that of a multicast MBS Session and not of a broadcast one",
    .fn = test_create_request_security_context_multicast_only
};

static const unit_test_t test_security_context_key_names_desc = {
    .name = "mbs-security-context: the keys of the keyList are unique, not empty and of at most 32 characters",
    .fn = test_security_context_key_names
};

static const unit_test_t test_security_context_copy_and_equal_desc = {
    .name = "mbs-security-context: a copy holds its own keys and equals its source",
    .fn = test_security_context_copy_and_equal
};

static const unit_test_t test_update_security_context_desc = {
    .name = "nmbsmf-mbs-session: an Update adds, replaces or removes the multicast session security context as a whole",
    .fn = test_update_security_context
};

__attribute__ ((constructor))
static void _init_session_security_context_tests()
{
    register_unit_test(&test_create_request_carries_security_context_desc);
    register_unit_test(&test_create_request_security_context_optional_values_desc);
    register_unit_test(&test_create_request_security_context_multicast_only_desc);
    register_unit_test(&test_security_context_key_names_desc);
    register_unit_test(&test_security_context_copy_and_equal_desc);
    register_unit_test(&test_update_security_context_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
