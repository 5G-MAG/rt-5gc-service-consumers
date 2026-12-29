/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#include <ctype.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "binding-indication.h"

/* The parameters of a Binding Indication that the 3gpp-Sbi-Routing-Binding header has as well */
static const char *const __routing_parameters[] = {
    "nfinst", "nfset", "nfservinst", "nfserviceset", "servname", "backupamfinst", "backupnf"
};

#define __NUM_ROUTING_PARAMETERS (sizeof(__routing_parameters) / sizeof(__routing_parameters[0]))

/* The next part of @p *cursor up to the separator that is outside a quoted string, trimmed, and the cursor behind it; `NULL` after the last part */
static char *__next_part(char **cursor, char separator)
{
    char *start, *end, *p;
    bool quoted = false;

    if (!*cursor) return NULL;
    start = *cursor;
    for (p = start; *p; p++) {
        if (*p == '"') quoted = !quoted;
        else if (*p == separator && !quoted) break;
    }
    if (*p) {
        *p = '\0';
        *cursor = p + 1;
    } else {
        *cursor = NULL;
    }
    while (*start && isspace((unsigned char)*start)) start++;
    end = start + strlen(start);
    while (end > start && isspace((unsigned char)end[-1])) end--;
    *end = '\0';
    return start;
}

/* A token of RFC 9110 clause 5.6.2, which is what the value of a parameter is */
static bool __is_token(const char *s)
{
    if (!s || !*s) return false;
    for (; *s; s++) {
        if (!isalnum((unsigned char)*s) && !strchr("!#$%&'*+-.^_`|~", *s)) return false;
    }
    return true;
}

static int __routing_parameter_index(const char *name)
{
    size_t i;

    for (i = 0; i < __NUM_ROUTING_PARAMETERS; i++) {
        if (!strcmp(name, __routing_parameters[i])) return (int)i;
    }
    return -1;
}

/* One Binding Indication of the header, the routing binding it gives (to be freed) in @p routing; `NULL` for the indications that are not usable
 * and for those of a no-redundancy binding. Returns `true` when the indication is usable.
 * A Binding Indication that has no binding entity ID for its binding level, or has a scope, is not one for the resource.
 * Basis: 3GPP TS 29.500 V19.7.1, clauses 5.2.3.2.5 and 5.2.3.2.6. */
static bool __indication_routing(char *indication, char **routing)
{
    char *cursor = indication, *part;
    const char *level;
    const char *values[__NUM_ROUTING_PARAMETERS] = {NULL};
    char *out;
    bool no_redundancy = false, complete;

    *routing = NULL;

    part = __next_part(&cursor, ';');
    if (!part || strncmp(part, "bl=", 3)) return false;
    level = part + 3;
    if (strcmp(level, "nf-instance") && strcmp(level, "nf-set") && strcmp(level, "nfservice-instance") && strcmp(level, "nfservice-set")) {
        return false;
    }
    out = ogs_msprintf("bl=%s", level);
    if (!out) return false;

    while ((part = __next_part(&cursor, ';')) != NULL) {
        char *eq = strchr(part, '=');
        const char *name, *value;
        int index;

        if (!eq) continue;
        *eq = '\0';
        name = part;
        value = eq + 1;
        while (isspace((unsigned char)*value)) value++;

        /* A Binding Indication with a scope is one for callbacks or for other services, not for the resource. */
        if (!strcmp(name, "scope")) {
            ogs_free(out);
            return false;
        }
        if (!strcmp(name, "no-redundancy")) {
            no_redundancy = !strcmp(value, "true");
            continue;
        }
        index = __routing_parameter_index(name);
        if (index < 0) continue;
        if (!__is_token(value)) {
            ogs_free(out);
            return false;
        }
        values[index] = value;
        out = ogs_mstrcatf(out, "; %s=%s", name, value);
    }

    /* The binding entity IDs that the binding level needs: nfinst, nfset, nfservinst, nfserviceset */
    if (!strcmp(level, "nf-instance")) complete = values[0] != NULL;
    else if (!strcmp(level, "nf-set")) complete = values[1] != NULL;
    else if (!strcmp(level, "nfservice-set")) complete = values[3] != NULL;
    else complete = values[2] != NULL && (values[3] != NULL || values[0] != NULL);

    /* A resource that is bound exclusively to one NF service instance is addressed without a routing binding. */
    if (complete && no_redundancy && strcmp(level, "nfservice-instance")) complete = false;

    if (!complete) {
        ogs_free(out);
        return false;
    }
    if (no_redundancy) {
        ogs_free(out);
        out = NULL;
    }
    *routing = out;
    return true;
}

bool _binding_indication_routing_from(const char *binding_header, char **routing)
{
    char *copy, *cursor, *indication;
    bool found = false;

    if (routing) *routing = NULL;
    if (!binding_header || !routing) return false;

    copy = ogs_strdup(binding_header);
    if (!copy) return false;
    cursor = copy;
    while (!found && (indication = __next_part(&cursor, ',')) != NULL) {
        found = __indication_routing(indication, routing);
    }
    ogs_free(copy);
    return found;
}

const char *_binding_indication_of_answer(const ogs_sbi_message_t *message, const ogs_sbi_response_t *response)
{
    ogs_hash_index_t *hi;

    if (message && message->http.custom.binding && message->http.custom.binding[0]) return message->http.custom.binding;
    if (!response || !response->http.headers) return NULL;
    for (hi = ogs_hash_first(response->http.headers); hi; hi = ogs_hash_next(hi)) {
        if (!ogs_strcasecmp(ogs_hash_this_key(hi), OGS_SBI_CUSTOM_BINDING)) {
            const char *value = ogs_hash_this_val(hi);
            return (value && value[0]) ? value : NULL;
        }
    }
    return NULL;
}

void _binding_indication_keep(char **held, const ogs_sbi_message_t *message, const ogs_sbi_response_t *response, bool created)
{
    char *routing = NULL;
    bool found;

    if (!held) return;
    found = _binding_indication_routing_from(_binding_indication_of_answer(message, response), &routing);
    if (found || created) {
        if (*held) ogs_free(*held);
        *held = routing;
    } else if (routing) {
        ogs_free(routing);
    }
}

void _binding_indication_set_routing(ogs_sbi_message_t *message, const char *held)
{
    if (!message) return;
    message->http.custom.routing_binding = (held && held[0]) ? (char *)held : NULL;
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
