/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

#include <regex.h>
#include <stdio.h>
#include <string.h>

#include "mbs-af-sc-schema.h"

#define MAX_DEPTH 48

typedef struct check_ctx_s {
    char *err;
    size_t err_len;
    bool merge_patch;
    bool strict;
    char path[320];
} check_ctx_t;

static bool check_node(check_ctx_t *ctx, const mbs_af_sc_node_t *node, const cJSON *json, int depth);

static bool fail(check_ctx_t *ctx, const char *what)
{
    if (ctx->err && ctx->err_len) {
        snprintf(ctx->err, ctx->err_len, "%s: %s", ctx->path[0] ? ctx->path : "(body)", what);
    }
    return false;
}

static bool group_present(const mbs_af_sc_req_group_t *grp, const cJSON *json)
{
    const char *const *n;

    for (n = grp->names; *n; n++) {
        if (!cJSON_GetObjectItemCaseSensitive((cJSON*)json, *n)) return false;
    }
    return true;
}

static bool check_string(check_ctx_t *ctx, const mbs_af_sc_node_t *node, const cJSON *json)
{
    const char *s = json->valuestring;
    size_t len = s ? strlen(s) : 0;

    if (!cJSON_IsString(json) || !s) return fail(ctx, "expected a string");
    if (node->enum_values) {
        const char *const *e;
        for (e = node->enum_values; *e; e++) {
            if (!strcmp(*e, s)) break;
        }
        if (!*e) return fail(ctx, "not one of the enumerated values");
    }
    if (node->min_length > 0 && len < (size_t)node->min_length) return fail(ctx, "shorter than minLength");
    if (node->max_length > 0 && len > (size_t)node->max_length) return fail(ctx, "longer than maxLength");
    if (node->pattern) {
        regex_t re;
        int rc;
        if (regcomp(&re, node->pattern, REG_EXTENDED | REG_NOSUB) == 0) {
            rc = regexec(&re, s, 0, NULL, 0);
            regfree(&re);
            if (rc != 0) return fail(ctx, "does not match the pattern of the data type");
        }
    }
    return true;
}

static bool check_number(check_ctx_t *ctx, const mbs_af_sc_node_t *node, const cJSON *json)
{
    if (!cJSON_IsNumber(json)) return fail(ctx, node->kind == MBS_AF_SC_KIND_INTEGER ? "expected an integer" :
                                                                                       "expected a number");
    if (node->kind == MBS_AF_SC_KIND_INTEGER && json->valuedouble != (double)(long long)json->valuedouble) {
        return fail(ctx, "expected an integer");
    }
    if (node->has_min && json->valuedouble < node->minimum) return fail(ctx, "below the minimum");
    if (node->has_max && json->valuedouble > node->maximum) return fail(ctx, "above the maximum");
    return true;
}

/* Does an alternative of attribute names hold an attribute that is write-only (and so is not in a response)? */
static bool group_has_write_only(const mbs_af_sc_node_t *node, const mbs_af_sc_req_group_t *g)
{
    const char *const *n;
    const mbs_af_sc_prop_t *p;

    for (n = g->names; *n; n++) {
        for (p = node->props; p && p->name; p++) {
            if (p->write_only && !strcmp(p->name, *n)) return true;
        }
    }
    return false;
}

static bool check_object(check_ctx_t *ctx, const mbs_af_sc_node_t *node, const cJSON *json, int depth)
{
    const mbs_af_sc_prop_t *p;
    const cJSON *child;
    size_t plen = strlen(ctx->path);
    int count = 0;
    bool ok = true;

    if (!cJSON_IsObject(json)) return fail(ctx, "expected an object");

    if (node->props && !ctx->merge_patch) {
        for (p = node->props; p->name; p++) {
            /* a write-only attribute is not in a response, so it cannot be mandatory there */
            if (p->required && !(p->write_only && !ctx->strict) &&
                !cJSON_GetObjectItemCaseSensitive((cJSON*)json, p->name)) {
                snprintf(ctx->path + plen, sizeof(ctx->path) - plen, "%s%s", plen ? "." : "", p->name);
                fail(ctx, "mandatory attribute is missing");
                ctx->path[plen] = '\0';
                return false;
            }
        }
    }

    cJSON_ArrayForEach(child, json) {
        const mbs_af_sc_node_t *cn = NULL;
        count++;
        if (node->props) {
            for (p = node->props; p->name; p++) {
                if (child->string && !strcmp(p->name, child->string)) {
                    cn = p->node;
                    /* a read-only attribute is set by the server: the AF does not send it */
                    if (ctx->strict && p->read_only) {
                        snprintf(ctx->path + plen, sizeof(ctx->path) - plen, "%s%s", plen ? "." : "", child->string);
                        fail(ctx, "attribute is read-only and not part of a request");
                        ctx->path[plen] = '\0';
                        return false;
                    }
                    break;
                }
            }
        }
        if (!cn) cn = node->items;
        if (!cn) {
            if (ctx->strict && node->props) {
                snprintf(ctx->path + plen, sizeof(ctx->path) - plen, "%s%s", plen ? "." : "",
                         child->string ? child->string : "?");
                fail(ctx, "attribute is not defined for the data type");
                ctx->path[plen] = '\0';
                return false;
            }
            continue;
        }
        snprintf(ctx->path + plen, sizeof(ctx->path) - plen, "%s%s", plen ? "." : "", child->string ? child->string : "?");
        if (!check_node(ctx, cn, child, depth + 1)) ok = false;
        ctx->path[plen] = '\0';
        if (!ok) return false;
    }

    if (node->min_items > 0 && count < node->min_items) return fail(ctx, "fewer properties than minProperties");
    if (node->max_items > 0 && count > node->max_items) return fail(ctx, "more properties than maxProperties");

    if (node->one_of && !ctx->merge_patch) {
        const mbs_af_sc_req_group_t *g;
        int present = 0;
        bool skip = false;
        for (g = node->one_of; g->names; g++) {
            if (group_present(g, json)) present++;
            else if (!ctx->strict && group_has_write_only(node, g)) skip = true;
        }
        if (present != 1 && !skip) return fail(ctx, "exactly one of the alternative attribute sets shall be present");
    }
    if (node->any_of && !ctx->merge_patch) {
        const mbs_af_sc_req_group_t *g;
        int present = 0;
        bool skip = false;
        for (g = node->any_of; g->names; g++) {
            if (group_present(g, json)) present++;
            else if (!ctx->strict && group_has_write_only(node, g)) skip = true;
        }
        if (!present && !skip) return fail(ctx, "at least one of the alternative attribute sets shall be present");
    }
    return true;
}

static bool check_array(check_ctx_t *ctx, const mbs_af_sc_node_t *node, const cJSON *json, int depth)
{
    const cJSON *el;
    size_t plen = strlen(ctx->path);
    int count = 0;

    if (!cJSON_IsArray(json)) return fail(ctx, "expected an array");
    cJSON_ArrayForEach(el, json) {
        if (node->items) {
            snprintf(ctx->path + plen, sizeof(ctx->path) - plen, "[%d]", count);
            if (!check_node(ctx, node->items, el, depth + 1)) {
                ctx->path[plen] = '\0';
                return false;
            }
            ctx->path[plen] = '\0';
        }
        count++;
    }
    if (node->min_items > 0 && count < node->min_items) return fail(ctx, "fewer entries than minItems");
    if (node->max_items > 0 && count > node->max_items) return fail(ctx, "more entries than maxItems");
    return true;
}

static bool check_alt(check_ctx_t *ctx, const mbs_af_sc_node_t *node, const cJSON *json, int depth)
{
    const mbs_af_sc_node_t *const *a;
    int matched = 0;
    check_ctx_t sub;

    for (a = node->alts; a && *a; a++) {
        sub = *ctx;
        sub.err = NULL;
        sub.err_len = 0;
        if (check_node(&sub, *a, json, depth + 1)) matched++;
    }
    if (node->alt_exactly_one) {
        if (matched != 1) return fail(ctx, matched ? "matches more than one alternative data type" :
                                                    "matches none of the alternative data types");
    } else if (!matched) {
        return fail(ctx, "matches none of the alternative data types");
    }
    return true;
}

static bool check_node(check_ctx_t *ctx, const mbs_af_sc_node_t *node, const cJSON *json, int depth)
{
    if (depth > MAX_DEPTH) return fail(ctx, "nested too deep");
    if (!node) return true;

    if (cJSON_IsNull(json)) {
        if (node->nullable || ctx->merge_patch || node->kind == MBS_AF_SC_KIND_ANY) return true;
        return fail(ctx, "null is not allowed");
    }

    switch (node->kind) {
    case MBS_AF_SC_KIND_ANY:
        return true;
    case MBS_AF_SC_KIND_STRING:
        return check_string(ctx, node, json);
    case MBS_AF_SC_KIND_INTEGER:
    case MBS_AF_SC_KIND_NUMBER:
        return check_number(ctx, node, json);
    case MBS_AF_SC_KIND_BOOLEAN:
        return cJSON_IsBool(json) ? true : fail(ctx, "expected a boolean");
    case MBS_AF_SC_KIND_OBJECT:
    case MBS_AF_SC_KIND_MAP:
        return check_object(ctx, node, json, depth);
    case MBS_AF_SC_KIND_ARRAY:
        return check_array(ctx, node, json, depth);
    case MBS_AF_SC_KIND_ALT:
        return check_alt(ctx, node, json, depth);
    }
    return true;
}

static bool run_check(const mbs_af_sc_node_t *node, const cJSON *json, unsigned flags, char *err, size_t err_len)
{
    check_ctx_t ctx;

    memset(&ctx, 0, sizeof(ctx));
    ctx.err = err;
    ctx.err_len = err_len;
    ctx.merge_patch = (flags & MBS_AF_SC_CHECK_MERGE_PATCH) != 0;
    ctx.strict = (flags & MBS_AF_SC_CHECK_STRICT) != 0;
    if (err && err_len) err[0] = '\0';
    if (!json) {
        fail(&ctx, "no body");
        return false;
    }
    return check_node(&ctx, node, json, 0);
}

bool mbs_af_sc_schema_check(const mbs_af_sc_node_t *node, const cJSON *json, char *err, size_t err_len)
{
    return run_check(node, json, 0, err, err_len);
}

bool mbs_af_sc_schema_check_merge_patch(const mbs_af_sc_node_t *node, const cJSON *json, char *err, size_t err_len)
{
    return run_check(node, json, MBS_AF_SC_CHECK_MERGE_PATCH, err, err_len);
}

bool mbs_af_sc_schema_check_flags(const mbs_af_sc_node_t *node, const cJSON *json, unsigned flags, char *err,
                                  size_t err_len)
{
    return run_check(node, json, flags, err, err_len);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
