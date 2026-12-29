/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2025 British Broadcasting Corporation
 * Author(s): David Waring <david.waring2@bbc.co.uk>
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#include <string.h>
#include <time.h>

#include "ogs-proto.h"
#include "ogs-sbi.h"

#include "macros.h"
#include "context.h"
#include "mbs-area-select.h"
#include "priv_mbs-service-area.h"
#include "nmbsmf-tmgi-build.h"
#include "utils.h"

#include "tmgi.h"
#include "priv_tmgi.h"

/* mb_smf_sc_tmgi Type functions */
MB_SMF_CLIENT_API mb_smf_sc_tmgi_t *mb_smf_sc_tmgi_create(mb_smf_sc_tmgi_result_cb callback, void *callback_data)
{
    _priv_tmgi_t *tmgi = _tmgi_create(callback, callback_data);
    _tmgi_send_allocate(tmgi);
    return _priv_tmgi_to_public(tmgi);
}

MB_SMF_CLIENT_API mb_smf_sc_tmgi_t *mb_smf_sc_tmgi_new()
{
    _priv_tmgi_t *tmgi = _tmgi_create(NULL, NULL);
    return _priv_tmgi_to_public(tmgi);
}

MB_SMF_CLIENT_API void mb_smf_sc_tmgi_free(mb_smf_sc_tmgi_t *tmgi)
{
    _tmgi_free(_priv_tmgi_from_public(tmgi));
}

MB_SMF_CLIENT_API bool mb_smf_sc_tmgi_equal(const mb_smf_sc_tmgi_t *a, const mb_smf_sc_tmgi_t *b)
{
    return _tmgi_equal(_priv_tmgi_from_public_const(a), _priv_tmgi_from_public_const(b));
}

MB_SMF_CLIENT_API mb_smf_sc_tmgi_t *mb_smf_sc_tmgi_set_mbs_service_id(mb_smf_sc_tmgi_t *tmgi, const char *mbs_svc_id)
{
    _tmgi_set_mbs_service_id(_priv_tmgi_from_public(tmgi), mbs_svc_id);
    return tmgi;
}

MB_SMF_CLIENT_API mb_smf_sc_tmgi_t *mb_smf_sc_tmgi_set_plmn(mb_smf_sc_tmgi_t *tmgi, uint16_t mcc, uint16_t mnc)
{
    _tmgi_set_plmn(_priv_tmgi_from_public(tmgi), mcc, mnc);
    return tmgi;
}

MB_SMF_CLIENT_API mb_smf_sc_tmgi_t *mb_smf_sc_tmgi_set_expiry_time(mb_smf_sc_tmgi_t *tmgi, time_t expiry_time)
{
    _tmgi_set_expiry_time(_priv_tmgi_from_public(tmgi), expiry_time);
    return tmgi;
}

MB_SMF_CLIENT_API mb_smf_sc_tmgi_t *mb_smf_sc_tmgi_set_mbs_service_area(mb_smf_sc_tmgi_t *tmgi, const mb_smf_sc_mbs_service_area_t *area)
{
    _priv_tmgi_t *priv = _priv_tmgi_from_public(tmgi);
    if (!priv) return tmgi;
    _mbs_service_area_copy(&priv->mbs_service_area, area);
    return tmgi;
}

MB_SMF_CLIENT_API mb_smf_sc_tmgi_t *mb_smf_sc_tmgi_set_callback(mb_smf_sc_tmgi_t *tmgi,
                                                                mb_smf_sc_tmgi_result_cb callback, void *callback_data)
{
    _tmgi_set_callback(_priv_tmgi_from_public(tmgi), callback, callback_data);
    return tmgi;
}

MB_SMF_CLIENT_API const char *mb_smf_sc_tmgi_repr(mb_smf_sc_tmgi_t *tmgi)
{
    return _tmgi_repr(_priv_tmgi_from_public(tmgi));
}

MB_SMF_CLIENT_API void mb_smf_sc_tmgi_send_allocate(mb_smf_sc_tmgi_t *tmgi)
{
    _tmgi_send_allocate(_priv_tmgi_from_public(tmgi));
}

MB_SMF_CLIENT_API void mb_smf_sc_tmgi_send_deallocate(mb_smf_sc_tmgi_t *tmgi)
{
    _tmgi_send_deallocate(_priv_tmgi_from_public(tmgi));
}

/* internal library functions */
_priv_tmgi_t *_tmgi_create(mb_smf_sc_tmgi_result_cb callback, void *callback_data)
{
    _priv_tmgi_t *tmgi = ogs_calloc(1, sizeof(*tmgi));

    tmgi->callback = callback;
    tmgi->callback_data = callback_data;
    tmgi->cache = ogs_calloc(1, sizeof(*tmgi->cache));

    _context_add_tmgi(tmgi);

    return tmgi;
}

void _tmgi_free(_priv_tmgi_t *tmgi)
{
    if (!tmgi) return;

    _context_remove_tmgi(tmgi);

    if (tmgi->tmgi.mbs_service_id) {
        ogs_free(tmgi->tmgi.mbs_service_id);
        tmgi->tmgi.mbs_service_id = NULL;
    }

    _mbs_service_area_free(tmgi->mbs_service_area);
    tmgi->mbs_service_area = NULL;
    _mbs_area_groups_free(tmgi->tmgi.area_groups);
    tmgi->tmgi.area_groups = NULL;

    if (tmgi->routing_binding) {
        ogs_free(tmgi->routing_binding);
        tmgi->routing_binding = NULL;
    }

    if (tmgi->cache) {
        if (tmgi->cache->repr) {
            ogs_free(tmgi->cache->repr);
            tmgi->cache->repr = NULL;
        }
        ogs_free(tmgi->cache);
        tmgi->cache = NULL;
    }

    if (tmgi->sbi_object) {
        _ref_count_sbi_object_unref(tmgi->sbi_object);
        tmgi->sbi_object = NULL;
    }

    ogs_free(tmgi);
}

_priv_tmgi_t *_tmgi_set_mbs_service_id(_priv_tmgi_t *tmgi, const char *mbs_service_id)
{
    tmgi->allocated = true;

    if (tmgi->tmgi.mbs_service_id == mbs_service_id) return tmgi;

    if (!tmgi->tmgi.mbs_service_id || !mbs_service_id || strcmp(tmgi->tmgi.mbs_service_id, mbs_service_id)) {
        if (tmgi->tmgi.mbs_service_id) {
            ogs_free(tmgi->tmgi.mbs_service_id);
            tmgi->tmgi.mbs_service_id = NULL;
        }
        if (mbs_service_id) tmgi->tmgi.mbs_service_id = ogs_strdup(mbs_service_id);

        _tmgi_clear_repr(tmgi);
    }

    return tmgi;
}

_priv_tmgi_t *_tmgi_set_plmn(_priv_tmgi_t *tmgi, uint16_t mcc, uint16_t mnc)
{
    tmgi->allocated = true;

    if (ogs_plmn_id_mcc(&tmgi->tmgi.plmn) != mcc || ogs_plmn_id_mnc(&tmgi->tmgi.plmn) != mnc) {
        uint16_t mnc_len = (mnc < 100)?2:3;

        ogs_plmn_id_build(&tmgi->tmgi.plmn, mcc, mnc, mnc_len);

        _tmgi_clear_repr(tmgi);
    }

    return tmgi;
}

_priv_tmgi_t *_tmgi_set_expiry_time(_priv_tmgi_t *tmgi, time_t expiry_time)
{
    tmgi->allocated = true;

    if (tmgi->tmgi.expiry_time != expiry_time) {
        _tmgi_clear_repr(tmgi);
        tmgi->tmgi.expiry_time = expiry_time;
    }

    return tmgi;
}

_priv_tmgi_t *_tmgi_set_callback(_priv_tmgi_t *tmgi, mb_smf_sc_tmgi_result_cb callback, void *callback_data)
{
    tmgi->callback = callback;
    tmgi->callback_data = callback_data;
    return tmgi;
}

void _tmgi_clear_repr(_priv_tmgi_t *tmgi)
{
    if (!tmgi || !tmgi->cache || !tmgi->cache->repr) return;
    ogs_free(tmgi->cache->repr);
    tmgi->cache->repr = NULL;
}

void _tmgi_send_allocate(_priv_tmgi_t *tmgi)
{
    if (!tmgi) return;

    ogs_list_t new_list = {};
    ogs_list_add(&new_list, tmgi);
    _tmgi_list_send_allocate(&new_list, NULL);
}

void _tmgi_send_allocate_all()
{
    const ogs_list_t *tmgis = _context_tmgis();
    ogs_list_t new_list = {};
    ogs_lnode_t *node;
    ogs_list_for_each(tmgis, node) {
        _priv_tmgi_t *tmgi = _priv_tmgi_from_private_lnode(node);
        if (!tmgi->allocated) {
            ogs_list_add(&new_list, tmgi);
        }
    }
    _tmgi_list_send_allocate(&new_list, NULL);
}

void _tmgi_send_refresh(_priv_tmgi_t *tmgi)
{
    if (!tmgi) return;

    ogs_list_t refresh_list = {};
    ogs_list_add(&refresh_list, tmgi);
    _tmgi_list_send_allocate(NULL, &refresh_list);
}

void _tmgi_send_refresh_all()
{
    const ogs_list_t *tmgis = _context_tmgis();
    ogs_list_t refresh_list = {};
    ogs_lnode_t *node;
    time_t now = time(NULL);
    ogs_list_for_each(tmgis, node) {
        _priv_tmgi_t *tmgi = _priv_tmgi_from_private_lnode(node);
        if (tmgi->allocated && tmgi->tmgi.expiry_time && tmgi->tmgi.expiry_time <= now) {
            ogs_list_add(&refresh_list, tmgi);
        }
    }
    _tmgi_list_send_allocate(NULL, &refresh_list);
}

void _tmgi_send_allocate_and_refresh_all()
{
    const ogs_list_t *tmgis = _context_tmgis();
    ogs_list_t new_list = {};
    ogs_list_t refresh_list = {};
    ogs_lnode_t *node;
    time_t now = time(NULL);
    ogs_list_for_each(tmgis, node) {
        _priv_tmgi_t *tmgi = _priv_tmgi_from_private_lnode(node);
        if (tmgi->allocated) {
            if (tmgi->tmgi.expiry_time && tmgi->tmgi.expiry_time <= now) {
                ogs_list_add(&refresh_list, tmgi);
            }
        } else {
            ogs_list_add(&new_list, tmgi);
        }
    }
    _tmgi_list_send_allocate(&new_list, &refresh_list);
}

void _tmgi_send_deallocate(_priv_tmgi_t *tmgi)
{
    if (!tmgi) return;

    ogs_list_t del_list = {};
    ogs_list_add(&del_list, tmgi);
    _tmgi_list_send_deallocate(&del_list);
}

/* The MBS service area of a TMGI that is to be allocated, when it has TAIs to choose the MB-SMF by */
static bool __tmgi_has_area(const _priv_tmgi_t *tmgi)
{
    return tmgi->mbs_service_area &&
           ogs_list_count(&tmgi->mbs_service_area->tais) + ogs_list_count(&tmgi->mbs_service_area->ncgi_tais) > 0;
}

static void __tmgi_list_send_allocate_one_request(const ogs_list_t *new_tmgis, const ogs_list_t *refresh_tmgis);

void _tmgi_list_send_allocate(const ogs_list_t *new_tmgis, const ogs_list_t *refresh_tmgis)
{
    if (!new_tmgis && !refresh_tmgis) return;

    /* A TMGI for an MBS service area is a request of its own, as its MB-SMF is chosen by the area, which TmgiAllocate does not carry.
       Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.2. */
    if (new_tmgis) {
        _priv_tmgi_t *node;
        size_t num_with_area = 0, i = 0;
        ogs_list_for_each(new_tmgis, node) {
            if (__tmgi_has_area(node)) num_with_area++;
        }
        if (num_with_area > 0) {
            _priv_tmgi_t **with_area = ogs_calloc(num_with_area, sizeof(*with_area));
            _priv_tmgi_t **without_area = ogs_calloc(ogs_list_count(new_tmgis) - num_with_area + 1, sizeof(*without_area));
            size_t num_without_area = 0;
            ogs_list_t others = {};
            ogs_list_t single;

            ogs_list_for_each(new_tmgis, node) {
                if (__tmgi_has_area(node)) with_area[i++] = node;
                else without_area[num_without_area++] = node;
            }
            /* the nodes are put into lists of their own: the list that was passed is not used again */
            for (i = 0; i < num_without_area; i++) ogs_list_add(&others, without_area[i]);
            if (num_without_area || refresh_tmgis) __tmgi_list_send_allocate_one_request(num_without_area ? &others : NULL, refresh_tmgis);
            for (i = 0; i < num_with_area; i++) {
                memset(&single, 0, sizeof(single));
                ogs_list_add(&single, with_area[i]);
                __tmgi_list_send_allocate_one_request(&single, NULL);
            }
            ogs_free(with_area);
            ogs_free(without_area);
            return;
        }
    }

    __tmgi_list_send_allocate_one_request(new_tmgis, refresh_tmgis);
}

static void __tmgi_list_send_allocate_one_request(const ogs_list_t *new_tmgis, const ogs_list_t *refresh_tmgis)
{
    if (!new_tmgis && !refresh_tmgis) return;

    {
        char *new_tmgi_list_str = _tmgi_list_repr(new_tmgis);
        char *refresh_tmgi_list_str = _tmgi_list_repr(refresh_tmgis);

        ogs_debug("Send create for TMGIs [%s] and refresh for TMGIs [%s]", new_tmgi_list_str, refresh_tmgi_list_str);

        ogs_free(new_tmgi_list_str);
        ogs_free(refresh_tmgi_list_str);
    }

    ogs_sbi_discovery_option_t *discovery_option = NULL;
    OpenAPI_service_name_e service_type = OpenAPI_service_name_nmbsmf_tmgi;
    ogs_sbi_object_t *sbi_object = NULL;

    if (new_tmgis) {
        discovery_option = ogs_sbi_discovery_option_new();
        OGS_SBI_FEATURES_SET(discovery_option->requester_features, OGS_SBI_NNRF_DISC_SERVICE_MAP);
        ogs_sbi_discovery_option_add_service_names(discovery_option, service_type);

        _ref_count_sbi_object_t *ref_count_sbi_object = _ref_count_sbi_object_new(); /* new discovery, use new sbi_object */
        _priv_tmgi_t *node;
        ogs_list_for_each(new_tmgis, node) {
            if (node->sbi_object) _ref_count_sbi_object_unref(node->sbi_object);
            node->sbi_object = _ref_count_sbi_object_ref(ref_count_sbi_object);
        }
        sbi_object = _ref_count_sbi_object_ptr(ref_count_sbi_object);
        _ref_count_sbi_object_unref(ref_count_sbi_object);
    } else {
        sbi_object = _ref_count_sbi_object_ptr(((_priv_tmgi_t*)ogs_list_first(refresh_tmgis))->sbi_object);
    }

    /* The MB-SMF of an allocation for an area is chosen among the candidates of the NRF, or asked for by the first TAI of the area.
       Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.2. */
    bool read_the_candidates = false;
    if (new_tmgis && discovery_option) {
        _priv_tmgi_t *first = ogs_list_first(new_tmgis);
        if (first && __tmgi_has_area(first)) {
            ogs_5gs_tai_t *area_tais = NULL;
            size_t num_area_tais = _mbs_service_area_collect_tais(first->mbs_service_area, &area_tais);
            read_the_candidates = _mbs_area_prepare_discovery(discovery_option, area_tais, num_area_tais);
            if (area_tais) ogs_free(area_tais);
        }
    }

    ogs_sbi_xact_t *xact = ogs_sbi_xact_add(0, sbi_object, service_type, discovery_option, _nmbsmf_tmgi_build_create,
                                            (void*)new_tmgis, (void*)refresh_tmgis);

    if (read_the_candidates) {
        ogs_sbi_discover_only(xact);
    } else {
        ogs_sbi_discover_and_send(xact);
    }
}

void _tmgi_list_send_deallocate(const ogs_list_t *tmgis)
{
    if (!tmgis || ogs_list_empty(tmgis)) return;

    {
        char *tmgi_list_str = _tmgi_list_repr(tmgis);
        ogs_debug("Send delete for TMGIs [%s]", tmgi_list_str);
        ogs_free(tmgi_list_str);
    }

    OpenAPI_service_name_e service_type = OpenAPI_service_name_nmbsmf_tmgi;
    _priv_tmgi_t *first_tmgi = ogs_list_first(tmgis);
    if (!first_tmgi->sbi_object) {
        first_tmgi->sbi_object = _ref_count_sbi_object_new();
    }
    ogs_sbi_object_t *sbi_object = _ref_count_sbi_object_ptr(first_tmgi->sbi_object);

    ogs_sbi_xact_t *xact = ogs_sbi_xact_add(0, sbi_object, service_type, NULL, _nmbsmf_tmgi_build_remove,
                                            (void*)tmgis, NULL);

    ogs_sbi_discover_and_send(xact);
}

char *_tmgi_list_repr(const ogs_list_t *tmgis)
{
    char *tmgi_list_str = ogs_strdup("");

    if (tmgis) {
        const char *sep = "";
        _priv_tmgi_t *node;
        ogs_list_for_each(tmgis, node) {
            tmgi_list_str = ogs_mstrcatf(tmgi_list_str, "%s{%s}", sep, _tmgi_repr(node));
            sep = ", ";
        }
    }

    return tmgi_list_str;
}

bool _tmgi_equal(const _priv_tmgi_t *a, const _priv_tmgi_t *b)
{
    if (a == b) return true;

    if (!a || !b) return false;

    if (a->tmgi.mbs_service_id || b->tmgi.mbs_service_id) {
        if (!a->tmgi.mbs_service_id || !b->tmgi.mbs_service_id) return false;
        if (strcmp(a->tmgi.mbs_service_id, b->tmgi.mbs_service_id) != 0) return false;
    }

    return memcmp(&a->tmgi.plmn, &b->tmgi.plmn, sizeof(a->tmgi.plmn)) == 0;
}

OpenAPI_tmgi_t *_tmgi_to_openapi_type(const _priv_tmgi_t *tmgi)
{
    if (!tmgi) return NULL;

    char *mbs_service_id = NULL;
    if (tmgi->tmgi.mbs_service_id) mbs_service_id = ogs_strdup(tmgi->tmgi.mbs_service_id);

    OpenAPI_plmn_id_t *plmn = OpenAPI_plmn_id_create(ogs_plmn_id_mcc_string(&tmgi->tmgi.plmn),
                                                     ogs_plmn_id_mnc_string(&tmgi->tmgi.plmn));

    return OpenAPI_tmgi_create(mbs_service_id, plmn);
}

const char *_tmgi_repr(const _priv_tmgi_t *tmgi)
{
    if (!tmgi) return NULL;

    if (!tmgi->cache->repr) {
        char buffer[OGS_PLMNIDSTRLEN];
        tmgi->cache->repr = ogs_msprintf("TMGI[%p (%p)]: plmn=%s",
                                         tmgi, _priv_tmgi_to_public_const(tmgi),
                                         ogs_plmn_id_to_string(&tmgi->tmgi.plmn, buffer));

        if (tmgi->tmgi.mbs_service_id) {
            tmgi->cache->repr = ogs_mstrcatf(tmgi->cache->repr, ", mbs_service_id=\"%s\"", tmgi->tmgi.mbs_service_id);
        }

        if (tmgi->tmgi.expiry_time) {
            char *exp_time_str = _time_string(ogs_time_from_sec(tmgi->tmgi.expiry_time));
            tmgi->cache->repr = ogs_mstrcatf(tmgi->cache->repr, ", expiry_time=%s", exp_time_str);
            ogs_free(exp_time_str);
        }
    }

    return tmgi->cache->repr;
}

_priv_tmgi_t *_tmgi_copy(_priv_tmgi_t **dest, const _priv_tmgi_t *src)
{
    /* no change, just return */
    if (*dest == src) return *dest;

    if (!src) {
        _tmgi_free(*dest);
        *dest = NULL;
        return NULL;
    }

    if (!*dest) *dest = _tmgi_create(src->callback, src->callback_data);

    _priv_tmgi_t *dst = *dest;

    if (dst->tmgi.mbs_service_id) {
        ogs_free(dst->tmgi.mbs_service_id);
        dst->tmgi.mbs_service_id = NULL;
    }
    if (src->tmgi.mbs_service_id) {
        dst->tmgi.mbs_service_id = ogs_strdup(src->tmgi.mbs_service_id);
    }

    memcpy(&dst->tmgi.plmn, &src->tmgi.plmn, sizeof(src->tmgi.plmn));

    dst->tmgi.expiry_time = src->tmgi.expiry_time;

    _ref_count_sbi_object_unref(dst->sbi_object);
    dst->sbi_object = _ref_count_sbi_object_ref(src->sbi_object);
    _tmgi_clear_repr(dst);

    return dst;
}

_priv_tmgi_t *_tmgi_find_matching_openapi_type(const OpenAPI_tmgi_t *api_tmgi)
{
    if (!api_tmgi) return NULL;
    const ogs_list_t *tmgis = _context_tmgis();
    _priv_tmgi_t *ret = NULL;
    if (tmgis) {
        ogs_lnode_t *node;
        ogs_list_for_each(tmgis, node) {
            _priv_tmgi_t *tmgi = _priv_tmgi_from_private_lnode(node);
            if (api_tmgi->mbs_service_id) {
                if (tmgi->tmgi.mbs_service_id) {
                    if (strcmp(api_tmgi->mbs_service_id, tmgi->tmgi.mbs_service_id)) continue;
                } else {
                    /* mbs-service-id could be allocated, so check if this tmgi has already been allocated */
                    if (tmgi->allocated) continue;
                }
            } else {
                if (tmgi->tmgi.mbs_service_id) continue;
            }

            if (tmgi->allocated) {
                /* Check PLMN for match if this is an allocated TMGI */
                char *mcc = ogs_plmn_id_mcc_string(&tmgi->tmgi.plmn);
                char *mnc = ogs_plmn_id_mnc_string(&tmgi->tmgi.plmn);
                bool same_plmn = !strcmp(api_tmgi->plmn_id->mcc, mcc) && !strcmp(api_tmgi->plmn_id->mnc, mnc);
                ogs_free(mcc);
                ogs_free(mnc);
                if (!same_plmn) continue;
            }

            ret = tmgi;
            break;
        }
    }
    return ret;
}

void _tmgi_replace_sbi_object(_priv_tmgi_t *tmgi, _ref_count_sbi_object_t *sbi_object)
{
    _ref_count_sbi_object_unref(tmgi->sbi_object);
    tmgi->sbi_object = _ref_count_sbi_object_ref(sbi_object);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
