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
#include <netinet/in.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "macros.h"
#include "context.h"
#include "log.h"
#include "mbs-area-select.h"
#include "ssm-addr.h"
#include "tai.h"
#include "tmgi.h"
#include "utils.h"
#include "mbs-status-subscription.h"
#include "nmbsmf-mbs-session-build.h"
#include "priv_associated-session-id.h"
#include "priv_mbs-security-context.h"
#include "priv_ext-mbs-service-area.h"
#include "priv_mbs-fsa-id.h"
#include "priv_mbs-session.h"
#include "priv_mbs-service-area.h"
#include "priv_mbs-service-info.h"
#include "priv_mbs-status-subscription.h"
#include "priv_ssm-addr.h"
#include "priv_tai.h"
#include "priv_tmgi.h"

#include "mbs-session.h"

/* Private types, variables and function prototypes */

typedef struct __mbs_session_find_subsc_filter_s {
    const char *correlation_id;
    _priv_mbs_status_subscription_t *found;
} __mbs_session_find_subsc_filter_t;

static int __mbs_session_find_subsc_hash_do(void *rec, const void *key, int klen, const void *value);
static int __update_status_subscription(void *rec, const void *key, int klen, const void *value);
static int __free_status_subscription(void *rec, const void *key, int klen, const void *value);

static cJSON *__activity_status_to_cJSON(mb_smf_sc_activity_status_e act_status);
static cJSON *__nr_red_cap_ue_info_to_cJSON(mb_smf_sc_nr_red_cap_ue_info_e info);
static bool __string_equal(const char *a, const char *b);
static bool __ogs_time_equal(const ogs_time_t *a, const ogs_time_t *b);
static bool __uint64_equal(const uint64_t *a, const uint64_t *b);
static bool __snssai_equal(const ogs_s_nssai_t *a, const ogs_s_nssai_t *b);

/*================ Public mbs_session functions =================*/
MB_SMF_CLIENT_API mb_smf_sc_mbs_session_t *mb_smf_sc_mbs_session_new()
{
    return mb_smf_sc_mbs_session_new_ipv4(NULL, NULL);
}

MB_SMF_CLIENT_API mb_smf_sc_mbs_session_t *mb_smf_sc_mbs_session_new_ipv4(const struct in_addr *source, const struct in_addr *dest)
{
    _priv_mbs_session_t *session = _mbs_session_new();

    if (source) {
        session->session.ssm = ogs_calloc(1, sizeof(*session->session.ssm));
        session->session.ssm->family = AF_INET;
        memcpy(&session->session.ssm->source.ipv4, source, sizeof(session->session.ssm->source.ipv4));
    }
    if (dest) {
        if (!session->session.ssm) {
            session->session.ssm = ogs_calloc(1, sizeof(*session->session.ssm));
            session->session.ssm->family = AF_INET;
        }
        memcpy(&session->session.ssm->dest_mc.ipv4, dest, sizeof(session->session.ssm->dest_mc.ipv4));
    }
    /* BUG FIX (C4): _mbs_session_new() leaves service_type at its zero-valued default,
       MBS_SERVICE_TYPE_BROADCAST -- correct for the empty session this function's own
       mb_smf_sc_mbs_session_new() wrapper builds (source=dest=NULL), but this function's own
       documented purpose is "a new multicast MBS Session using the IPv4 SSM"; an SSM is a
       Multicast-only concept (TS 23.247) with no Broadcast equivalent. A caller using this
       documented constructor as intended and not separately assigning the public service_type
       field afterward got BROADCAST reported to the SMF regardless of the SSM it just built. */
    if (session->session.ssm) {
        session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    }

    _context_add_mbs_session(session);

    return _priv_mbs_session_to_public(session);
}

MB_SMF_CLIENT_API mb_smf_sc_mbs_session_t *mb_smf_sc_mbs_session_new_ipv6(const struct in6_addr *source, const struct in6_addr *dest)
{
    _priv_mbs_session_t *session = _mbs_session_new();

    if (source) {
        session->session.ssm = ogs_calloc(1, sizeof(*session->session.ssm));
        session->session.ssm->family = AF_INET6;
        memcpy(&session->session.ssm->source.ipv6, source, sizeof(session->session.ssm->source.ipv6));
    }
    if (dest) {
        if (!session->session.ssm) {
            session->session.ssm = ogs_calloc(1, sizeof(*session->session.ssm));
            session->session.ssm->family = AF_INET6;
        }
        memcpy(&session->session.ssm->dest_mc.ipv6, dest, sizeof(session->session.ssm->dest_mc.ipv6));
    }
    /* BUG FIX (C4): see mb_smf_sc_mbs_session_new_ipv4()'s identical comment. */
    if (session->session.ssm) {
        session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    }

    _context_add_mbs_session(session);

    return _priv_mbs_session_to_public(session);
}

MB_SMF_CLIENT_API void mb_smf_sc_mbs_session_delete(mb_smf_sc_mbs_session_t *mbs_session)
{
    _priv_mbs_session_t *session = _priv_mbs_session_from_public(mbs_session);

    if (!session) return;

    session->deleted = true;
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_tmgi(mb_smf_sc_mbs_session_t *session, mb_smf_sc_tmgi_t *tmgi)
{
    _priv_mbs_session_t *sess = _priv_mbs_session_from_public(session);
    _priv_tmgi_t *t = _priv_tmgi_from_public(tmgi);
    return _mbs_session_set_tmgi(sess, t);
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_add_subscription(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_status_subscription_t *subscription)
{
    _priv_mbs_session_t *sess = _priv_mbs_session_from_public(session);
    _priv_mbs_status_subscription_t *subsc = _priv_mbs_status_subscription_from_public(subscription);

    if (!sess || !subscription || sess->deleted) return false;

    if (!sess->active_subscriptions) {
        sess->active_subscriptions = ogs_hash_make();
    }

    if (subsc->id) {
        // Remove from active list of current mbs session
        ogs_hash_set(subsc->session->active_subscriptions, subsc->id, OGS_HASH_KEY_STRING, NULL);

        _mbs_status_subscription_send_delete(subsc);

        // forget the assigned id
        ogs_free(subsc->id);
        subsc->id = NULL;
    }
    // Add to new subscription list
    ogs_list_add(&sess->new_subscriptions, subsc);
    subsc->session = sess;
    subsc->changed = true;

    return true;
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_remove_subscription(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_status_subscription_t *subscription)
{
    _priv_mbs_session_t *sess = _priv_mbs_session_from_public(session);
    _priv_mbs_status_subscription_t *subsc = _priv_mbs_status_subscription_from_public(subscription);

    if (!sess || !subsc || sess->deleted) return false;
    if (subsc->session != sess) return false; // wrong session
    if (subsc->id) {
        // active subscription - move to deleted list
        if (sess->active_subscriptions) {
            ogs_hash_set(sess->active_subscriptions, subsc->id, OGS_HASH_KEY_STRING, NULL);
        }
        ogs_list_add(&sess->deleted_subscriptions, subsc);
        subsc->changed = true;
    } else {
        // if subscription is still in new list, just remove
        _priv_mbs_status_subscription_t *next, *node;
        ogs_list_for_each_safe(&sess->new_subscriptions, next, node) {
            if (node == subsc) {
                ogs_list_remove(&sess->new_subscriptions, node);
                _mbs_status_subscription_delete(node);
                subsc->changed = true;
                break;
            }
        }
    }

    return true;
}

MB_SMF_CLIENT_API mb_smf_sc_mbs_status_subscription_t *mb_smf_sc_mbs_session_find_subscription(const mb_smf_sc_mbs_session_t *session, const char *subscription_id)
{
    const _priv_mbs_session_t *sess = _priv_mbs_session_from_public_const(session);
    return _priv_mbs_status_subscription_to_public(_mbs_session_find_active_subscription(sess, subscription_id));
}

MB_SMF_CLIENT_API mb_smf_sc_mbs_status_subscription_t *mb_smf_sc_mbs_session_find_subscription_by_correlation(const mb_smf_sc_mbs_session_t *session, const char *correlation_id)
{
    const _priv_mbs_session_t *sess = _priv_mbs_session_from_public_const(session);
    return _priv_mbs_status_subscription_to_public(_mbs_session_find_subscription(sess, correlation_id));
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_push_all_changes()
{
    ogs_list_t *sessions = _context_mbs_sessions();
    _priv_mbs_session_t *sess, *next;
    bool ret = false;
    ogs_list_for_each_safe(sessions, next, sess) {
        /* Any session sent, as documented; an unchanged session sends nothing and is no failure. */
        if (_mbs_session_push_changes(sess)) ret = true;
    }
    return ret;
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_callback(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data)
{
    return _mbs_session_set_callback(_priv_mbs_session_from_public(session), callback, data);
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_create_callback(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data)
{
    return _mbs_session_set_create_callback(_priv_mbs_session_from_public(session), callback, data);
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_update_callback(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data)
{
    return _mbs_session_set_update_callback(_priv_mbs_session_from_public(session), callback, data);
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_delete_callback(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data)
{
    return _mbs_session_set_delete_callback(_priv_mbs_session_from_public(session), callback, data);
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_callback_with_freefn(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data, mb_smf_sc_mbs_session_cb_data_free_fn data_free_fn)
{
    return _mbs_session_set_callback_freefn(_priv_mbs_session_from_public(session), callback, data, data_free_fn);
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_create_callback_with_freefn(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data, mb_smf_sc_mbs_session_cb_data_free_fn data_free_fn)
{
    return _mbs_session_set_create_callback_freefn(_priv_mbs_session_from_public(session), callback, data, data_free_fn);
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_update_callback_with_freefn(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data, mb_smf_sc_mbs_session_cb_data_free_fn data_free_fn)
{
    return _mbs_session_set_update_callback_freefn(_priv_mbs_session_from_public(session), callback, data, data_free_fn);
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_delete_callback_with_freefn(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data, mb_smf_sc_mbs_session_cb_data_free_fn data_free_fn)
{
    return _mbs_session_set_delete_callback_freefn(_priv_mbs_session_from_public(session), callback, data, data_free_fn);
}

MB_SMF_CLIENT_API const char *mb_smf_sc_mbs_session_get_resource_id(const mb_smf_sc_mbs_session_t *session)
{
    if (!session) return NULL;
    return _priv_mbs_session_from_public_const(session)->id;
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_push_changes(mb_smf_sc_mbs_session_t *session)
{
    if (!session) return false;
    _priv_mbs_session_t *sess = _priv_mbs_session_from_public(session);
    return _mbs_session_push_changes(sess);
}

MB_SMF_CLIENT_API OpenAPI_mbs_session_id_t *mb_smf_sc_mbs_session_create_mbs_session_id(mb_smf_sc_mbs_session_t *session)
{
    if (!session) return NULL;
    _priv_mbs_session_t *sess = _priv_mbs_session_from_public(session);
    return _mbs_session_create_mbs_session_id(sess);
}

/*==================== Protected mbs_session functions ====================*/

_priv_mbs_session_t *_mbs_session_new()
{
    /* create new mbs_session object */
    _priv_mbs_session_t *session = (_priv_mbs_session_t*)ogs_calloc(1, sizeof(*session));

    /* set defaults */
    session->session.tmgi_req = true;

    return session;
}

void _mbs_session_delete(_priv_mbs_session_t *session)
{
    if (!session) return;

    // mb_smf_sc_mbs_session_t session->session
    _mbs_session_public_free(session->previous_session);
    session->previous_session = NULL;

    _mbs_session_release_callback_data(session);

    _priv_mbs_status_subscription_t *next, *node;

    ogs_list_for_each_safe(&session->new_subscriptions, next, node) {
        ogs_list_remove(&session->new_subscriptions, node);
        _mbs_status_subscription_delete(node);
    }

    if (session->active_subscriptions) {
        ogs_hash_do(__free_status_subscription, session, session->active_subscriptions);
        ogs_hash_destroy(session->active_subscriptions);
        session->active_subscriptions = NULL;
    }

    ogs_list_for_each_safe(&session->deleted_subscriptions, next, node) {
        ogs_list_remove(&session->new_subscriptions, node);
        _mbs_status_subscription_delete(node);
    }

    if (session->id) {
        ogs_free(session->id);
        session->id = NULL;
    }

    if (session->sbi_object) {
        _ref_count_sbi_object_unref(session->sbi_object);
        session->sbi_object = NULL;
    }

    if (session->routing_binding) {
        ogs_free(session->routing_binding);
        session->routing_binding = NULL;
    }

    _mbs_session_public_clear(&session->session);

    // session
    ogs_free(session);
}

void _mbs_session_public_free(mb_smf_sc_mbs_session_t *session)
{
    if (!session) return;
    _mbs_session_public_clear(session);
    ogs_free(session);
}

void _mbs_session_public_clear(mb_smf_sc_mbs_session_t *session)
{
    if (!session) return;

    if (session->ssm) {
        ogs_free(session->ssm);
        session->ssm = NULL;
    }

    if (session->tmgi_req && session->tmgi != NULL) {
        _tmgi_free(_priv_tmgi_from_public(session->tmgi));
    }
    session->tmgi = NULL;
    session->tmgi_req = true;

    if (session->mb_upf_udp_tunnel) {
        ogs_freeaddrinfo(session->mb_upf_udp_tunnel);
        session->mb_upf_udp_tunnel = NULL;
    }

    if (session->area_session_id) {
        ogs_free(session->area_session_id);
        session->area_session_id = NULL;
    }

    if (session->area_session_policy_id) {
        ogs_free(session->area_session_policy_id);
        session->area_session_policy_id = NULL;
    }

    _mbs_service_area_free(session->mbs_service_area);
    session->mbs_service_area = NULL;

    _ext_mbs_service_area_free(session->ext_mbs_service_area);
    session->ext_mbs_service_area = NULL;

    _mbs_service_area_free(session->red_mbs_service_area);
    session->red_mbs_service_area = NULL;

    _mbs_area_groups_free(session->area_groups);
    session->area_groups = NULL;

    if (session->nid) {
        ogs_free(session->nid);
        session->nid = NULL;
    }

    if (session->dnn) {
        ogs_free(session->dnn);
        session->dnn = NULL;
    }

    if (session->snssai) {
        ogs_free(session->snssai);
        session->snssai = NULL;
    }

    if (session->start_time) {
        ogs_free(session->start_time);
        session->start_time = NULL;
    }

    if (session->termination_time) {
        ogs_free(session->termination_time);
        session->termination_time = NULL;
    }

    _mbs_service_info_free(session->mbs_service_info);
    session->mbs_service_info = NULL;

    _mbs_fsa_ids_clear(&session->mbs_fsa_ids);

    _associated_session_id_free(session->associated_session_id);
    session->associated_session_id = NULL;

    _mbs_security_context_free(session->mbs_security_context);
    session->mbs_security_context = NULL;
}

void _mbs_session_public_copy(mb_smf_sc_mbs_session_t **dest, const mb_smf_sc_mbs_session_t * const src)
{
    if (!src) {
        if (*dest) {
            _mbs_session_public_clear(*dest);
            ogs_free(*dest);
            *dest = NULL;
        }
        return;
    }

    if (!*dest) {
        *dest = (mb_smf_sc_mbs_session_t*)ogs_calloc(1, sizeof(**dest));
    }

    mb_smf_sc_mbs_session_t *dst = *dest;

    /* copy service type */
    dst->service_type = src->service_type;

    /* copy SSM */
    if (src->ssm) {
        if (!dst->ssm) {
            dst->ssm = (mb_smf_sc_ssm_addr_t*)ogs_calloc(1, sizeof(*dst->ssm));
        }
        memcpy(dst->ssm, src->ssm, sizeof(*dst->ssm));
    } else {
        if (dst->ssm) {
            ogs_free(dst->ssm);
            dst->ssm = NULL;
        }
    }

    /* copy TMGI (we don't own if we didn't request it, so copying pointer is fine) */
    if (src->tmgi_req) {
        /* source owns the TMGI, so copy it too */
        _priv_tmgi_t *dest_tmgi = _priv_tmgi_from_public(dst->tmgi);
        _tmgi_copy(&dest_tmgi, _priv_tmgi_from_public_const(src->tmgi));
        dst->tmgi = _priv_tmgi_to_public(dest_tmgi);
    } else {
        /* source doesn't own TMGI because it wasn't requested, so copying pointer is fine */
        dst->tmgi = src->tmgi;
    }

    /* copy UDP tunnel */
    if (dst->mb_upf_udp_tunnel) ogs_freeaddrinfo(dst->mb_upf_udp_tunnel);
    ogs_copyaddrinfo(&dst->mb_upf_udp_tunnel, src->mb_upf_udp_tunnel);

    /* copy tunnel request flag */
    dst->tunnel_req = src->tunnel_req;

    /* copy tmgi request flag */
    dst->tmgi_req = src->tmgi_req;

    /* copy location dependent flag */
    dst->location_dependent = src->location_dependent;

    /* copy any ue indicator flag */
    dst->any_ue_ind = src->any_ue_ind;

    /* copy contact PCF on update flag */
    dst->contact_pcf_ind = src->contact_pcf_ind;

    /* copy area session id (each copy owns its own, both are freed with the session) */
    if (src->area_session_id) {
        if (!dst->area_session_id) dst->area_session_id = ogs_calloc(1, sizeof(*dst->area_session_id));
        *dst->area_session_id = *src->area_session_id;
    } else if (dst->area_session_id) {
        ogs_free(dst->area_session_id);
        dst->area_session_id = NULL;
    }

    if (src->area_session_policy_id) {
        if (!dst->area_session_policy_id) dst->area_session_policy_id = ogs_calloc(1, sizeof(*dst->area_session_policy_id));
        *dst->area_session_policy_id = *src->area_session_policy_id;
    } else if (dst->area_session_policy_id) {
        ogs_free(dst->area_session_policy_id);
        dst->area_session_policy_id = NULL;
    }

    /* copy mbs service area lists */
    _mbs_service_area_copy(&dst->mbs_service_area, src->mbs_service_area);

    /* copy external mbs service area lists */
    _ext_mbs_service_area_copy(&dst->ext_mbs_service_area, src->ext_mbs_service_area);

    /* copy the MB-SMF supplied reduced mbs service area */
    _mbs_service_area_copy(&dst->red_mbs_service_area, src->red_mbs_service_area);

    /* copy NID (each copy owns its own, both are freed with the session) */
    if (src->nid) {
        if (!dst->nid) dst->nid = ogs_calloc(1, sizeof(*dst->nid));
        *dst->nid = *src->nid;
    } else if (dst->nid) {
        ogs_free(dst->nid);
        dst->nid = NULL;
    }

    /* copy dnn */
    if (dst->dnn) {
        ogs_free(dst->dnn);
        dst->dnn = NULL;
    }
    if (src->dnn) dst->dnn = ogs_strdup(src->dnn);

    /* copy snssai */
    if (src->snssai) {
        if (!dst->snssai) dst->snssai = (ogs_s_nssai_t*)ogs_calloc(1, sizeof(*dst->snssai));
        dst->snssai->sst = src->snssai->sst;
        dst->snssai->sd = src->snssai->sd;
    } else {
        if (dst->snssai) {
            ogs_free(dst->snssai);
            dst->snssai = NULL;
        }
    }

    /* The copy owns its times: both are freed by _mbs_session_public_clear().
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.2.1. */
    if (src->start_time) {
        if (!dst->start_time) dst->start_time = ogs_calloc(1, sizeof(*dst->start_time));
        ogs_assert(dst->start_time);
        *dst->start_time = *src->start_time;
    } else if (dst->start_time) {
        ogs_free(dst->start_time);
        dst->start_time = NULL;
    }

    if (src->termination_time) {
        if (!dst->termination_time) dst->termination_time = ogs_calloc(1, sizeof(*dst->termination_time));
        ogs_assert(dst->termination_time);
        *dst->termination_time = *src->termination_time;
    } else if (dst->termination_time) {
        ogs_free(dst->termination_time);
        dst->termination_time = NULL;
    }

    /* copy mbs service info */
    _mbs_service_info_copy(&dst->mbs_service_info, src->mbs_service_info);

    /* copy activity status */
    dst->activity_status = src->activity_status;

    /* copy MBS FSA IDs */
    _mbs_fsa_ids_copy(&dst->mbs_fsa_ids, &src->mbs_fsa_ids);

    /* copy associated session id */
    _associated_session_id_copy(&dst->associated_session_id, src->associated_session_id);

    /* copy the multicast session security context */
    _mbs_security_context_copy(&dst->mbs_security_context, src->mbs_security_context);

    /* copy NR RedCap UE information and the features that the MB-SMF confirmed */
    dst->nr_red_cap_ue_info = src->nr_red_cap_ue_info;
    dst->supported_features = src->supported_features;
}

bool _mbs_session_public_equal(const mb_smf_sc_mbs_session_t *a, const mb_smf_sc_mbs_session_t *b)
{
    if (a == b) return true; /* same object or both NULL */

    /* compare two MBS sessions */
    if (!a || !b) return false; /* one NULL and the other not NULL is not equal */

    /* both set, compare the fields, simple types first then more complex later */
    if (a->service_type != b->service_type) return false;
    if (a->tunnel_req != b->tunnel_req) return false;
    if (a->tmgi_req != b->tmgi_req) return false;
    if (a->location_dependent != b->location_dependent) return false;
    if (a->any_ue_ind != b->any_ue_ind) return false;
    if (a->contact_pcf_ind != b->contact_pcf_ind) return false;
    if (a->activity_status != b->activity_status) return false;
    /* NR RedCap UE information is only an Update where the MB-SMF confirmed the feature (see the patch list) */
    if ((b->supported_features & MB_SMF_SC_FEATURE_REDCAP) && a->nr_red_cap_ue_info != b->nr_red_cap_ue_info) return false;

    /* check pointers for optional fields, not equal if one set and one NULL */
    if (!a->ssm != !b->ssm) return false;
    if (!a->tmgi != !b->tmgi) return false;
    if (!a->mb_upf_udp_tunnel != !b->mb_upf_udp_tunnel) return false;
    if (!a->area_session_id != !b->area_session_id) return false;
    if (!a->nid != !b->nid) return false;
    if (!a->mbs_service_area != !b->mbs_service_area) return false;
    if (!a->area_session_policy_id != !b->area_session_policy_id) return false;
    if (!a->ext_mbs_service_area != !b->ext_mbs_service_area) return false;
    if (!a->dnn != !b->dnn) return false;
    if (!a->snssai != !b->snssai) return false;
    if (!a->start_time != !b->start_time) return false;
    if (!a->termination_time != !b->termination_time) return false;
    if (!a->mbs_service_info != !b->mbs_service_info) return false;
    if (!a->associated_session_id != !b->associated_session_id) return false;
    if (!a->mbs_security_context != !b->mbs_security_context) return false;

    /* check array sizes */
    if (ogs_list_count(&a->mbs_fsa_ids) != ogs_list_count(&b->mbs_fsa_ids)) return false;

    /* check pointed to types, simple types first */
    if (a->area_session_id && *a->area_session_id != *b->area_session_id) return false;
    if (a->nid && *a->nid != *b->nid) return false;
    if (a->start_time && *a->start_time != *b->start_time) return false;
    if (a->area_session_policy_id && *a->area_session_policy_id != *b->area_session_policy_id) return false;
    if (a->termination_time && *a->termination_time != *b->termination_time) return false;
    if (a->dnn && strcmp(a->dnn, b->dnn)) return false;
    if (a->ssm && !mb_smf_sc_ssm_equal(a->ssm, b->ssm)) return false;
    if (a->tmgi && !mb_smf_sc_tmgi_equal(a->tmgi, b->tmgi)) return false;
    /* a->mb_upf_udp_tunnel is read-only, so ignore for comparison */
    if (a->mbs_service_area && !_mbs_service_area_equal(a->mbs_service_area, b->mbs_service_area)) return false;
    if (a->ext_mbs_service_area && !_ext_mbs_service_area_equal(a->ext_mbs_service_area, b->ext_mbs_service_area))
        return false;
    if (a->snssai && memcmp(a->snssai, b->snssai, sizeof(*a->snssai))) return false;
    if (a->mbs_service_info && !_mbs_service_info_equal(a->mbs_service_info, b->mbs_service_info)) return false;
    if (a->associated_session_id && !_associated_session_id_equal(a->associated_session_id, b->associated_session_id))
        return false;
    if (a->mbs_security_context && !_mbs_security_context_equal(a->mbs_security_context, b->mbs_security_context))
        return false;

    /* check array contents */
    if (!_mbs_fsa_ids_equal(&a->mbs_fsa_ids, &b->mbs_fsa_ids)) return false;

    return true;
}

ogs_list_t *_mbs_session_public_patch_list(const mb_smf_sc_mbs_session_t *a, const mb_smf_sc_mbs_session_t *b)
{
    ogs_list_t *patches = NULL;

    if (a != b) {
        /* add patches for changed fields for changing a to b */
        if (!a) {
            /* completely new (shouldn't happen for an update) */
            ogs_error("Attempt to update an MBS Session when create should be used");
            return NULL;
        }

        if (!b) {
            /* completely remove (shouldn't happen for an update) */
            ogs_error("Attempt to update an MBS Session when delete should be used");
            return NULL;
        }
#define FIELD_NOT_UPDATEABLE(field, name) \
        do { \
            if (a->field != b->field) { \
                ogs_warn("Attempt to update MBS Session " name " is ignored"); \
            } \
        } while (0)
#define FIELD_STRUCT_NOT_UPDATEABLE(field, name, equalfn) \
        do { \
            if (!equalfn(a->field, b->field)) { \
                ogs_warn("Attempt to update MBS Session " name " is ignored"); \
            } \
        } while (0)
#define FIELD_INLINE_NOT_UPDATEABLE(field, name, equalfn) \
        do { \
            if (!equalfn(&a->field, &b->field)) { \
                ogs_warn("Attempt to update MBS Session " name " is ignored"); \
            } \
        } while (0)
#define PATCH_FIELD(field, attribute, jsonfn) \
        do { \
            if (a->field != b->field) { \
                _json_patch_t *patch = _json_patch_new(OpenAPI_patch_operation_replace, "/" attribute, jsonfn(b->field)); \
                if (!patches) patches = (ogs_list_t*)ogs_calloc(1,sizeof(*patches)); \
                ogs_list_add(patches, patch); \
            } \
        } while (0)
#define PATCH_NULLABLE_FIELD(field, attribute, jsonfn, nullval) \
        do { \
            if (a->field != b->field) { \
                _json_patch_t *patch = NULL; \
                if (a->field == nullval) { \
                    patch = _json_patch_new(OpenAPI_patch_operation_add, "/" attribute, jsonfn(b->field)); \
                } else if (b->field == nullval) { \
                    patch = _json_patch_new(OpenAPI_patch_operation__remove, "/" attribute, NULL); \
                } else { \
                    patch = _json_patch_new(OpenAPI_patch_operation_replace, "/" attribute, jsonfn(b->field)); \
                } \
                if (!patches) patches = (ogs_list_t*)ogs_calloc(1,sizeof(*patches)); \
                ogs_list_add(patches, patch); \
            } \
        } while (0)
#define PATCH_INLINE_FIELD(field, attribute, listfn) \
        do { \
            patches = _json_patches_append_list(patches, listfn(&a->field, &b->field), "/" attribute); \
        } while(0)
#define APPEND_PATCH_LIST(field, attribute, listfn) \
        do { \
            patches = _json_patches_append_list(patches, listfn(a->field, b->field), "/" attribute); \
        } while (0)
#define APPEND_INLINE_PATCH_LIST(field, attribute, listfn) \
        do { \
            patches = _json_patches_append_list(patches, listfn(&a->field, &b->field), "/" attribute); \
        } while (0)

        FIELD_NOT_UPDATEABLE(service_type, "service type");
        FIELD_STRUCT_NOT_UPDATEABLE(ssm, "SSM", _ssm_addr_equal);
        FIELD_STRUCT_NOT_UPDATEABLE(tmgi, "TMGI", mb_smf_sc_tmgi_equal);
        /* mb_upf_udp_tunnel is read-only */
        FIELD_NOT_UPDATEABLE(tunnel_req, "request udp tunnel flag");
        FIELD_NOT_UPDATEABLE(tmgi_req, "request TMGI flag");
        FIELD_NOT_UPDATEABLE(location_dependent, "location dependant flag");
        FIELD_NOT_UPDATEABLE(any_ue_ind, "any UE indicator flag");
        PATCH_FIELD(contact_pcf_ind, "contactPcfInd", cJSON_CreateBool);
        /* area_session_id is read-only */
        FIELD_STRUCT_NOT_UPDATEABLE(nid, "NID", __uint64_equal);
        APPEND_PATCH_LIST(mbs_service_area, "mbsServiceArea", _mbs_service_area_patch_list);
        /* extMbsServiceArea is for N33 only, so no patch is made for it over Nmbsmf.
         * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.6. */
        FIELD_STRUCT_NOT_UPDATEABLE(ext_mbs_service_area, "external MBS service area", _ext_mbs_service_area_equal);
        FIELD_STRUCT_NOT_UPDATEABLE(dnn, "DNN", __string_equal);
        FIELD_STRUCT_NOT_UPDATEABLE(snssai, "S-NSSAI", __snssai_equal);
        FIELD_STRUCT_NOT_UPDATEABLE(start_time, "start time", __ogs_time_equal);
        FIELD_STRUCT_NOT_UPDATEABLE(termination_time, "termination time", __ogs_time_equal);
        APPEND_PATCH_LIST(mbs_service_info, "mbsServInfo", _mbs_service_info_patch_list);
        if (a->service_type == MBS_SERVICE_TYPE_BROADCAST) {
            FIELD_NOT_UPDATEABLE(activity_status, "activity status");
            APPEND_INLINE_PATCH_LIST(mbs_fsa_ids, "mbsFsaIdList", _mbs_fsa_ids_patch_list);
            /* NR RedCap UE information of a broadcast session is updated only as a feature the MB-SMF confirmed.
             * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.3.1; 3GPP TS 29.500 V19.7.1, clause 6.6.2. */
            if (b->supported_features & MB_SMF_SC_FEATURE_REDCAP) {
                PATCH_NULLABLE_FIELD(nr_red_cap_ue_info, "nrRedCapUeInfo", __nr_red_cap_ue_info_to_cJSON,
                                     MBS_SESSION_NR_RED_CAP_UE_INFO_NONE);
            } else {
                FIELD_NOT_UPDATEABLE(nr_red_cap_ue_info, "NR RedCap UE information (feature REDCAP not confirmed by the MB-SMF)");
            }
        } else {
            FIELD_NOT_UPDATEABLE(nr_red_cap_ue_info, "NR RedCap UE information (broadcast MBS Sessions only)");
            PATCH_NULLABLE_FIELD(activity_status, "activityStatus", __activity_status_to_cJSON, MBS_SESSION_ACTIVITY_STATUS_NONE);
            FIELD_INLINE_NOT_UPDATEABLE(mbs_fsa_ids, "MBS FSA Ids", _mbs_fsa_ids_equal);
        }
        /* associated_session_id not present in current Open5GS model */
        /* The multicast session security context is replaced as a whole where it is another one: the MBSF gives the MB-SMF the
         * updated context when the MSK or the MTK changes. A broadcast MBS session has none to modify.
         * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.3.1. */
        if (a->service_type != MBS_SERVICE_TYPE_BROADCAST && !_mbs_security_context_equal(a->mbs_security_context, b->mbs_security_context)) {
            OpenAPI_mbs_security_context_t *openapi = _mbs_security_context_to_openapi(b->mbs_security_context);
            _json_patch_t *patch = NULL;

            if (openapi) {
                patch = _json_patch_new(a->mbs_security_context ? OpenAPI_patch_operation_replace : OpenAPI_patch_operation_add,
                                        "/mbsSecurityContext", OpenAPI_mbs_security_context_convertToJSON(openapi));
                OpenAPI_mbs_security_context_free(openapi);
            } else if (a->mbs_security_context) {
                patch = _json_patch_new(OpenAPI_patch_operation__remove, "/mbsSecurityContext", NULL);
            }
            if (patch) {
                if (!patches) patches = (ogs_list_t*)ogs_calloc(1,sizeof(*patches));
                ogs_list_add(patches, patch);
            }
        }
        /* area_session_policy_id is given in the Create request only: the Update has no attribute for it */

#undef FIELD_NOT_UPDATEABLE
#undef FIELD_STRUCT_NOT_UPDATEABLE
#undef FIELD_INLINE_NOT_UPDATEABLE
#undef PATCH_FIELD
#undef PATCH_NULLABLE_FIELD
#undef PATCH_INLINE_FIELD
#undef APPEND_PATCH_LIST
#undef APPEND_INLINE_PATCH_LIST
    }

    return patches;
}

ogs_list_t *_mbs_session_patch_list(const _priv_mbs_session_t *session)
{
    return _mbs_session_public_patch_list(session->previous_session, &session->session);
}

bool _mbs_session_set_tmgi(_priv_mbs_session_t *session, _priv_tmgi_t *tmgi)
{
    if (!session || session->deleted) return false;
    if (session->session.tmgi != _priv_tmgi_to_public(tmgi)) {
        if (session->session.tmgi && tmgi && _tmgi_equal(tmgi, _priv_tmgi_from_public(session->session.tmgi))) return true;
        session->session.tmgi = _priv_tmgi_to_public(tmgi);
        if (tmgi) {
            _ref_count_sbi_object_t *old_sbi_obj = session->sbi_object;
            session->sbi_object = _ref_count_sbi_object_ref(tmgi->sbi_object);
            _ref_count_sbi_object_unref(old_sbi_obj);
            session->session.tmgi_req = false;
        }
    }
    return true;
}

bool _mbs_session_set_callback(_priv_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data)
{
    return _mbs_session_set_callback_freefn(session, callback, data, NULL);
}

bool _mbs_session_set_create_callback(_priv_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data)
{
    return _mbs_session_set_create_callback_freefn(session, callback, data, NULL);
}

bool _mbs_session_set_update_callback(_priv_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data)
{
    return _mbs_session_set_update_callback_freefn(session, callback, data, NULL);
}

bool _mbs_session_set_delete_callback(_priv_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data)
{
    return _mbs_session_set_delete_callback_freefn(session, callback, data, NULL);
}

bool _mbs_session_set_callback_freefn(_priv_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data,
                                       mb_smf_sc_mbs_session_cb_data_free_fn data_free)
{
    /* A deleted session may not gain a callback, but must always be able to lose one. An application
       deletes a session and then frees what its callback points at, detaching the callback first;
       refusing that detach left the delete-result callback aimed at freed memory, and the MB-SMF's
       answer to the DELETE then called into it. */
    if (!session) return false;
    if (session->deleted && callback) return false;
    bool result = true;
    result &= _mbs_session_set_create_callback_freefn(session, callback, data, data_free);
    result &= _mbs_session_set_update_callback_freefn(session, callback, data, data_free);
    result &= _mbs_session_set_delete_callback_freefn(session, callback, data, data_free);
    return result;
}

bool _mbs_session_set_create_callback_freefn(_priv_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data,
                                             mb_smf_sc_mbs_session_cb_data_free_fn data_free)
{
    if (session->create_result_cb_data != data) _mbs_session_release_create_callback_data(session);
    session->create_result_cb = callback;
    session->create_result_cb_data = data;
    session->create_cb_data_free = data_free;
    return true;
}

bool _mbs_session_set_update_callback_freefn(_priv_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data,
                                             mb_smf_sc_mbs_session_cb_data_free_fn data_free)
{
    if (session->update_result_cb_data != data) _mbs_session_release_update_callback_data(session);
    session->update_result_cb = callback;
    session->update_result_cb_data = data;
    session->update_cb_data_free = data_free;
    return true;
}

bool _mbs_session_set_delete_callback_freefn(_priv_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data,
                                             mb_smf_sc_mbs_session_cb_data_free_fn data_free)
{
    if (session->delete_result_cb_data != data) _mbs_session_release_delete_callback_data(session);
    session->delete_result_cb = callback;
    session->delete_result_cb_data = data;
    session->delete_cb_data_free = data_free;
    return true;
}

bool _mbs_session_push_changes(_priv_mbs_session_t *sess)
{
    if (!sess) return false;

    ogs_debug("Pushing changes for MbsSession [%p (%p)]", sess, _priv_mbs_session_to_public(sess));

    if (sess->deleted) {
        ogs_debug("Session has been deleted, sending removal request...");
        _mbs_session_send_remove(sess);
        return true;
    }

    if (!sess->previous_session) {
        /* No cached copy of accepted MB-SMF version so this must be new, push it */
        ogs_debug("New MbsSession");
        _mbs_session_send_create(sess);
        return true;
    }

    if (!_mbs_session_public_equal(sess->previous_session, &sess->session)) {
        ogs_debug("MbsSession changed, updating");
        if (!mb_smf_sc_ssm_equal(sess->previous_session->ssm, sess->session.ssm)) {
            ogs_debug("SSM changed, recreating MbsSession");
            /* SSM address change */
            if (sess->previous_session && sess->previous_session->ssm) {
                /* remove session at old SSM */
                _mbs_session_send_remove(sess);
            }

            /* create new session (includes subscriptions) */
            _mbs_session_send_create(sess);

            return true;
        }

        if (!_tmgi_equal(_priv_tmgi_from_public_const(sess->previous_session->tmgi),
                         _priv_tmgi_from_public_const(sess->session.tmgi))) {
            ogs_debug("TMGI changed, recreating MbsSession");
            /* TMGI change */
            if (sess->previous_session && sess->previous_session->tmgi) {
                /* remove session for previous TMGI */
                _mbs_session_send_remove(sess);
            }

            /* create new session (includes subscriptions) */
            _mbs_session_send_create(sess);

            return true;
        }

        _mbs_session_send_update(sess);
    } else {
        ogs_debug("MbsSession [%p (%p)] not changed", sess, _priv_mbs_session_to_public(sess));
        /* main session not changed, let's update the subscriptions */
        _mbs_session_subscriptions_update(sess);
        /* Nothing was sent for the MBS Session, so no result will be reported for it. Answering true
           here told the application a result was coming: one that waits for it before pushing again
           never pushed again. */
        return false;
    }

    /* let's update the subscriptions */
    _mbs_session_subscriptions_update(sess);

    return true;
}

void _mbs_session_send_create(_priv_mbs_session_t *session)
{
    if (!session) return;

    ogs_debug("Send create for MbsSession [%p (%p)]", session, _priv_mbs_session_to_public(session));

    ogs_sbi_discovery_option_t *discovery_option = ogs_sbi_discovery_option_new();
    OpenAPI_service_name_e service_type = OpenAPI_service_name_nmbsmf_mbssession;

    OGS_SBI_FEATURES_SET(discovery_option->requester_features, OGS_SBI_NNRF_DISC_SERVICE_MAP);
    ogs_sbi_discovery_option_add_service_names(discovery_option, service_type);

    if (session->session.tmgi) {
        ogs_sbi_discovery_option_add_target_plmn_list(discovery_option, &session->session.tmgi->plmn);
    }

    /* The MB-SMF of a session with an MBS service area is one whose MB-SMF service area covers the whole of it.
     * Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.2. */
    ogs_5gs_tai_t *area_tais = NULL;
    size_t num_area_tais = _mbs_service_area_collect_tais(session->session.mbs_service_area, &area_tais);
    bool read_the_candidates = _mbs_area_prepare_discovery(discovery_option, area_tais, num_area_tais);
    if (area_tais) ogs_free(area_tais);

    if (!session->sbi_object) session->sbi_object = _ref_count_sbi_object_new();

    ogs_sbi_object_t *sbi_object = _ref_count_sbi_object_ptr(session->sbi_object);

    ogs_sbi_xact_t *xact = ogs_sbi_xact_add(0, sbi_object, service_type, discovery_option,
                                            _nmbsmf_mbs_session_build_create, session, NULL);

    if (read_the_candidates) {
        ogs_sbi_discover_only(xact);
    } else {
        ogs_sbi_discover_and_send(xact);
    }
}

void _mbs_session_send_update(_priv_mbs_session_t *session)
{
    if (!session) return;

    ogs_debug("Send update for MbsSession [%p (%p)]", session, _priv_mbs_session_to_public(session));

    OpenAPI_service_name_e service_type = OpenAPI_service_name_nmbsmf_mbssession;

    ogs_sbi_object_t *sbi_object = _ref_count_sbi_object_ptr(session->sbi_object);
    ogs_sbi_xact_t *xact = ogs_sbi_xact_add(0, sbi_object, service_type, NULL,
                                            _nmbsmf_mbs_session_build_update, session, NULL);
    ogs_sbi_discover_and_send(xact);
}

void _mbs_session_send_remove(_priv_mbs_session_t *session)
{
    if (!session) return;
    if (!session->id) {
        /* The session was never created, just remove */
        _mbs_session_do_deleted_callback(session);
        _context_remove_mbs_session(session);
        return;
    }

    ogs_debug("Send removal of MbsSession [%p (%p)]", session, _priv_mbs_session_to_public(session));

    OpenAPI_service_name_e service_type = OpenAPI_service_name_nmbsmf_mbssession;

    /* Shouldn't need discovery options as we are talking to previously discovered MB-SMF (details in session->sbi_object) */

    ogs_sbi_object_t *sbi_object = _ref_count_sbi_object_ptr(session->sbi_object);
    ogs_sbi_xact_t *xact = ogs_sbi_xact_add(0, sbi_object, service_type, NULL,
                                            _nmbsmf_mbs_session_build_remove, session, NULL);

    ogs_sbi_discover_and_send(xact);
}

void _mbs_session_release_callback_data(_priv_mbs_session_t *sess)
{
    _mbs_session_release_create_callback_data(sess);
    _mbs_session_release_update_callback_data(sess);
    _mbs_session_release_delete_callback_data(sess);
}

void _mbs_session_release_create_callback_data(_priv_mbs_session_t *sess)
{
    if (!sess) return;
    if (!sess->create_result_cb_data) return;
    if (sess->create_cb_data_free && sess->create_result_cb_data != sess->delete_result_cb_data &&
         sess->create_result_cb_data != sess->update_result_cb_data) {
        sess->create_cb_data_free(sess->create_result_cb_data);
    }
    sess->create_result_cb_data = NULL;
}

void _mbs_session_release_update_callback_data(_priv_mbs_session_t *sess)
{
    if (!sess) return;
    if (!sess->update_result_cb_data) return;
    if (sess->update_cb_data_free && sess->update_result_cb_data != sess->create_result_cb_data &&
         sess->update_result_cb_data != sess->delete_result_cb_data) {
        sess->update_cb_data_free(sess->update_result_cb_data);
    }
    sess->update_result_cb_data = NULL;
}

void _mbs_session_release_delete_callback_data(_priv_mbs_session_t *sess)
{
    if (!sess) return;
    if (!sess->delete_result_cb_data) return;
    if (sess->delete_cb_data_free && sess->delete_result_cb_data != sess->create_result_cb_data &&
         sess->delete_result_cb_data != sess->update_result_cb_data) {
        sess->delete_cb_data_free(sess->delete_result_cb_data);
    }
    sess->delete_result_cb_data = NULL;
}

void _mbs_session_do_create_callback(_priv_mbs_session_t *sess, int result, const OpenAPI_problem_details_t *problem_details)
{
    if (!sess) return;
    if (!sess->create_result_cb) return;

    sess->create_result_cb(_priv_mbs_session_to_public(sess), result, problem_details, sess->create_result_cb_data);
}

void _mbs_session_do_update_callback(_priv_mbs_session_t *sess, int result, const OpenAPI_problem_details_t *problem_details)
{
    if (!sess) return;
    if (!sess->update_result_cb) return;

    sess->update_result_cb(_priv_mbs_session_to_public(sess), result, problem_details, sess->update_result_cb_data);
}

void _mbs_session_do_delete_callback(_priv_mbs_session_t *sess, int result, const OpenAPI_problem_details_t *problem_details)
{
    if (!sess) return;
    if (!sess->delete_result_cb) return;

    sess->delete_result_cb(_priv_mbs_session_to_public(sess), result, problem_details, sess->delete_result_cb_data);
}

void _mbs_session_do_created_callback(_priv_mbs_session_t *session)
{
    _mbs_session_do_create_callback(session, OGS_OK, NULL);
}

void _mbs_session_do_deleted_callback(_priv_mbs_session_t *session)
{
    _mbs_session_do_delete_callback(session, OGS_DONE, NULL);
}

void _mbs_session_do_updated_callback(_priv_mbs_session_t *session)
{
    _mbs_session_do_update_callback(session, OGS_OK, NULL);
}

void _mbs_session_do_create_error_callback(_priv_mbs_session_t *session, const OpenAPI_problem_details_t *problem_details)
{
    _mbs_session_do_create_callback(session, OGS_ERROR, problem_details);
}

void _mbs_session_do_create_timeout_callback(_priv_mbs_session_t *session)
{
    _mbs_session_do_create_callback(session, OGS_ETIMEDOUT, NULL);
}

void _mbs_session_do_update_error_callback(_priv_mbs_session_t *session, const OpenAPI_problem_details_t *problem_details)
{
    _mbs_session_do_update_callback(session, OGS_ERROR, problem_details);
}

void _mbs_session_do_update_timeout_callback(_priv_mbs_session_t *session)
{
    _mbs_session_do_update_callback(session, OGS_ETIMEDOUT, NULL);
}

void _mbs_session_subscriptions_update(_priv_mbs_session_t *sess)
{
    /* Process subscription updates for the MBS Session */
    _priv_mbs_status_subscription_t *next, *node;

    /* Add new ones that haven't been requested yet */
    ogs_list_for_each_safe(&sess->new_subscriptions, next, node) {
        if (node->changed) _mbs_status_subscription_send_create(node);
        node->changed = false;
    }

    /* Do any updates to existing subscriptions */
    if (sess->active_subscriptions) {
        ogs_hash_do(__update_status_subscription, sess, sess->active_subscriptions);
    }

    /* Remove any subscriptions pending deletion */
    ogs_list_for_each_safe(&sess->deleted_subscriptions, next, node) {
        _mbs_status_subscription_send_delete(node);
        node->changed = false;
        // TODO: move this to response processing?
        ogs_list_remove(&sess->deleted_subscriptions, node);
        _mbs_status_subscription_delete(node);
    }
}

_priv_mbs_status_subscription_t *_mbs_session_find_active_subscription(const _priv_mbs_session_t *session, const char *id)
{
    if (!session || !id || session->deleted || !session->active_subscriptions) return NULL;
    return (_priv_mbs_status_subscription_t*)ogs_hash_get(session->active_subscriptions, id, OGS_HASH_KEY_STRING);
}

_priv_mbs_status_subscription_t *_mbs_session_find_subscription(const _priv_mbs_session_t *session, const char *correlation_id)
{
    if (!session || session->deleted) return NULL;

    _priv_mbs_status_subscription_t *subsc;
    ogs_list_for_each(&session->new_subscriptions, subsc) {
        if (!correlation_id && !subsc->correlation_id) return subsc;
        if (correlation_id && subsc->correlation_id && !strcmp(correlation_id, subsc->correlation_id)) return subsc;
    }

    __mbs_session_find_subsc_filter_t filter = {
        .correlation_id = correlation_id,
        .found = NULL
    };

    if (session->active_subscriptions) {
        if (!ogs_hash_do(__mbs_session_find_subsc_hash_do, &filter, session->active_subscriptions)) {
            return filter.found;
        }
    }

    return NULL;
}

OpenAPI_mbs_session_id_t *_mbs_session_create_mbs_session_id(_priv_mbs_session_t *session)
{
    OpenAPI_mbs_session_id_t *mbs_session_id = NULL;
    /* mbsSessionId.ssm is MULTICAST-only: the SMF rejects it combined with tmgiAllocReq for any
     * other service_type ("... service_type is not MULTICAST", nmbsmf-handler.c; TS 29.532
     * V18.6.0 does not state this restriction in prose -- checked directly, not assumed). Not
     * TS 29.514/29.502 as previously cited here: neither governs Nmbsmf_MBSSession. BROADCAST
     * carries only tmgi here; its content-delivery SSM is the flat top-level "ssm" field, from
     * _mbs_session_create_ssm(). */
    bool include_ssm_in_session_id = session->session.ssm &&
        session->session.service_type != MBS_SERVICE_TYPE_BROADCAST;
    if (include_ssm_in_session_id || session->session.tmgi) {
        /* The NID of an SNPN goes with the TMGI or the SSM.
         * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.6. */
        mbs_session_id = OpenAPI_mbs_session_id_create(NULL /*tmgi*/, NULL /*ssm*/,
                session->session.nid ? _uint64_to_hex_str(*session->session.nid, 11, 11) : NULL);
    }
    if (include_ssm_in_session_id) {
        OpenAPI_ip_addr_t *src = NULL, *dest = NULL;
        if (session->session.ssm->family == AF_INET) {
            src = _openapi_ip_addr_from_inaddr(&session->session.ssm->source.ipv4);
            dest = _openapi_ip_addr_from_inaddr(&session->session.ssm->dest_mc.ipv4);
        } else {
            src = _openapi_ip_addr_from_in6addr(&session->session.ssm->source.ipv6);
            dest = _openapi_ip_addr_from_in6addr(&session->session.ssm->dest_mc.ipv6);
        }
        mbs_session_id->ssm = OpenAPI_ssm_create(src, dest);
    }
    if (session->session.tmgi) {
        OpenAPI_plmn_id_t *plmn_id = OpenAPI_plmn_id_create(ogs_plmn_id_mcc_string(&session->session.tmgi->plmn),
                                                            ogs_plmn_id_mnc_string(&session->session.tmgi->plmn));
        mbs_session_id->tmgi = OpenAPI_tmgi_create(ogs_strdup(session->session.tmgi->mbs_service_id), plmn_id);
    }
    return mbs_session_id;
}

/*========================== Local private functions ==========================*/

static int __mbs_session_find_subsc_hash_do(void *rec, const void *key, int klen, const void *value)
{
    _priv_mbs_status_subscription_t *subsc = (_priv_mbs_status_subscription_t*)value;
    __mbs_session_find_subsc_filter_t *filter = (__mbs_session_find_subsc_filter_t*)rec;
    if (!filter->correlation_id && !subsc->correlation_id) {
        filter->found = subsc;
        return 0;
    }
    if (filter->correlation_id && subsc->correlation_id && !strcmp(filter->correlation_id, subsc->correlation_id)) {
        filter->found = subsc;
        return 0;
    }
    return 1;
}

static int __update_status_subscription(void *rec, const void *key, int klen, const void *value)
{
    //_priv_mbs_session_t *sess = (_priv_mbs_session_t*)rec;
    _priv_mbs_status_subscription_t *subsc = (_priv_mbs_status_subscription_t*)value;
    if (subsc->changed) {
        _mbs_status_subscription_send_update(subsc);
        subsc->changed = false;
    }
    return 1;
}

static int __free_status_subscription(void *rec, const void *key, int klen, const void *value)
{
    ogs_hash_t *hash = (ogs_hash_t*)rec;
    _priv_mbs_status_subscription_t *subsc = (_priv_mbs_status_subscription_t*)value;
    ogs_hash_set(hash, key, klen, NULL);
    _mbs_status_subscription_delete(subsc);
    return 1;
}

static cJSON *__activity_status_to_cJSON(mb_smf_sc_activity_status_e act_status)
{
    switch (act_status) {
    case MBS_SESSION_ACTIVITY_STATUS_ACTIVE:
        return cJSON_CreateString("ACTIVE");
    case MBS_SESSION_ACTIVITY_STATUS_INACTIVE:
        return cJSON_CreateString("INACTIVE");
    default:
        break;
    }
    return cJSON_CreateNull();
}

static cJSON *__nr_red_cap_ue_info_to_cJSON(mb_smf_sc_nr_red_cap_ue_info_e info)
{
    OpenAPI_nr_red_cap_ue_info_e value = _mbs_session_nr_red_cap_to_openapi(info);
    if (value == OpenAPI_nr_red_cap_ue_info_NULL) return cJSON_CreateNull();
    return cJSON_CreateString(OpenAPI_nr_red_cap_ue_info_ToString(value));
}

static bool __string_equal(const char *a, const char *b)
{
    if (a == b) return true;
    if (!a || !b) return false;
    return strcmp(a,b) == 0;
}

static bool __ogs_time_equal(const ogs_time_t *a, const ogs_time_t *b)
{
    if (a == b) return true;
    if (!a || !b) return false;
    return *a == *b;
}

static bool __uint64_equal(const uint64_t *a, const uint64_t *b)
{
    if (a == b) return true;
    if (!a || !b) return false;
    return *a == *b;
}

static bool __snssai_equal(const ogs_s_nssai_t *a, const ogs_s_nssai_t *b)
{
    if (a == b) return true;
    if (!a || !b) return false;

    return a->sst == b->sst && a->sd.v == b->sd.v;
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
