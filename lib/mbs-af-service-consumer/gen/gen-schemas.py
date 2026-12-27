#!/usr/bin/env python3
# License: 5G-MAG Public License (v1.0)
#
# For full license terms please see the LICENSE file distributed with this
# program. If this file is missing then the license can be retrieved from
# https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
#
"""Generate the schema and operation tables of the MBS AF service consumer library.

The tables are read from the OpenAPI files published with the 3GPP specifications (the files of the specification
cache of the 3gpp-fetch tool), so that the library validates what it sends and what it receives against the same
data model that the specifications define. Every file that a $ref points to is followed, so a type of TS 29.571 that
an API of TS 29.522 uses is checked as well.

Usage: gen-schemas.py [--cache DIR] [--fallback DIR] --out-dir DIR

The pinned versions are in ROOTS below. A file that is not part of the cache (TS 29.122 is not published as a
specification archive of its own in the cache) is taken from the fallback directory, the OpenAPI files that the
Open5GS wrap carries.
"""
import argparse
import os
import re
import sys

import yaml

TAGS = {
    "MBSTMGI": "TMGI",
    "MBSSession": "SESSION",
    "MBSUserService": "USER_SERVICE",
    "MBSUserDataIngestSession": "UD_INGEST",
    "MBSGroupMsgDelivery": "GROUP_MSG",
    "MBSPolicyAuthorization": "POLICY_AUTH",
    "IPTVConfiguration": "IPTV",
    "Nmbsf_MBSUserService": "MBSF_USER_SERVICE",
    "Nmbsf_MBSUserDataIngestSession": "MBSF_UD_INGEST",
    "Nbsf_Management": "BSF",
}

# The operations of an API that the library carries, when it is not all of them
ONLY_OPS = {
    "Nbsf_Management": {"GetPCFMbsBinding"},
}

ROOTS = [
    # (api short name, file, spec, release, version)
    ("MBSTMGI", "TS29522_MBSTMGI.yaml", "29.522", "Rel-19", "19.7.0"),
    ("MBSSession", "TS29522_MBSSession.yaml", "29.522", "Rel-19", "19.7.0"),
    ("MBSUserService", "TS29522_MBSUserService.yaml", "29.522", "Rel-19", "19.7.0"),
    ("MBSUserDataIngestSession", "TS29522_MBSUserDataIngestSession.yaml", "29.522", "Rel-19", "19.7.0"),
    ("MBSGroupMsgDelivery", "TS29522_MBSGroupMsgDelivery.yaml", "29.522", "Rel-19", "19.7.0"),
    ("MBSPolicyAuthorization", "TS29537_Npcf_MBSPolicyAuthorization.yaml", "29.537", "Rel-19", "19.4.0"),
    ("IPTVConfiguration", "TS29522_IPTVConfiguration.yaml", "29.522", "Rel-19", "19.7.0"),
    ("Nmbsf_MBSUserService", "TS29580_Nmbsf_MBSUserService.yaml", "29.580", "Rel-19", "19.6.0"),
    ("Nmbsf_MBSUserDataIngestSession", "TS29580_Nmbsf_MBSUserDataIngestSession.yaml", "29.580", "Rel-19", "19.6.0"),
    ("Nbsf_Management", "TS29521_Nbsf_Management.yaml", "29.521", "Rel-19", "19.7.0"),
]

SPEC_RE = re.compile(r"^TS(\d\d)(\d\d\d)_")


class Resolver:
    def __init__(self, cache, fallback):
        self.cache = cache
        self.fallback = fallback
        self.docs = {}
        self.paths = {}
        self.pinned = {}
        for _, f, spec, rel, ver in ROOTS:
            self.pinned[f] = os.path.join(cache, rel, "TS_" + spec, ver, f)

    def find(self, fname):
        if fname in self.pinned and os.path.exists(self.pinned[fname]):
            return self.pinned[fname]
        m = SPEC_RE.match(fname)
        if m:
            spec = "%s.%s" % (m.group(1), m.group(2))
            for rel in ("Rel-19", "Rel-20"):
                d = os.path.join(self.cache, rel, "TS_" + spec)
                if not os.path.isdir(d):
                    continue
                vers = [v for v in os.listdir(d) if re.match(r"^\d+(\.\d+)+$", v)]
                for ver in sorted(vers, key=lambda v: [int(x) for x in v.split(".")], reverse=True):
                    p = os.path.join(d, ver, fname)
                    if os.path.exists(p):
                        return p
        p = os.path.join(self.fallback, fname)
        if os.path.exists(p):
            return p
        raise SystemExit("cannot find " + fname)

    def load(self, fname):
        if fname not in self.docs:
            p = self.find(fname)
            self.paths[fname] = p
            with open(p) as fh:
                self.docs[fname] = yaml.safe_load(fh)
        return self.docs[fname]


def c_str(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def ere_pattern(p):
    """Translate an ECMA 262 pattern into a POSIX ERE if that is possible without changing its meaning."""
    if "(?" in p or "\\p" in p or "\\u" in p:
        return None
    q = p.replace("\\d", "[0-9]").replace("\\.", "[.]").replace("\\-", "-")
    q = q.replace("\\/", "/").replace("\\_", "_")
    if "\\" in q.replace("\\\\", ""):
        # remaining escapes: keep only those that are valid in an ERE as literals
        if re.search(r"\\[^.\[\]()*+?{}|^$\\wWsSbB]", q):
            return None
    return q


class Gen:
    def __init__(self, resolver):
        self.r = resolver
        self.node_ids = {}      # (file, name) -> c identifier
        self.node_defs = []     # (cid, c text)
        self.fwd = []
        self.counter = 0
        self.order = []

    # ----- naming
    def cid_for(self, fname, name):
        key = (fname, name)
        if key not in self.node_ids:
            short = re.sub(r"\.yaml$", "", fname)
            self.node_ids[key] = "n_%s_%s" % (re.sub(r"\W", "_", short), re.sub(r"\W", "_", name))
        return self.node_ids[key]

    def anon(self):
        self.counter += 1
        return "n_anon_%d" % self.counter

    # ----- schema conversion
    def ref_target(self, fname, ref):
        if ref.startswith("#"):
            return fname, ref.split("/")[-1], ref
        f, rest = ref.split("#")
        return f, rest.split("/")[-1], rest

    def node_for_ref(self, fname, ref):
        f, name, path = self.ref_target(fname, ref)
        if "/schemas/" not in ref:
            raise SystemExit("unexpected ref " + ref)
        cid = self.cid_for(f, name)
        if (f, name) not in self.done:
            self.done.add((f, name))
            doc = self.r.load(f)
            sch = doc["components"]["schemas"][name]
            self.fwd.append(cid)
            text = self.emit_node(f, sch, cid, "%s#%s" % (f, name))
            self.node_defs.append((cid, text))
        return cid

    def emit_inline(self, fname, sch, label):
        if "$ref" in sch and len(sch) == 1:
            return self.node_for_ref(fname, sch["$ref"])
        cid = self.anon()
        self.fwd.append(cid)
        text = self.emit_node(fname, sch, cid, label)
        self.node_defs.append((cid, text))
        return cid

    def flatten(self, fname, sch):
        """Merge allOf members (and $ref aliases) into a single dict of the keys that matter."""
        out = {"properties": {}, "required": [], "oneOf_req": [], "anyOf_req": [], "alts": None, "alt_mode": None}
        self._merge(fname, sch, out)
        return out

    def _merge(self, fname, sch, out):
        if "$ref" in sch:
            f, name, _ = self.ref_target(fname, sch["$ref"])
            tgt = self.r.load(f)["components"]["schemas"][name]
            # keep the reference as an alternative when the target is not a plain object
            self._merge(f, tgt, out)
            for k in ("description",):
                pass
            return
        for sub in sch.get("allOf", []):
            self._merge(fname, sub, out)
        for k in ("type", "enum", "nullable", "pattern", "minLength", "maxLength", "minimum", "maximum", "items",
                  "minItems", "maxItems", "minProperties", "maxProperties", "additionalProperties", "format",
                  "exclusiveMinimum", "exclusiveMaximum"):
            if k in sch:
                out[k] = sch[k]
                out["_file_" + k] = fname
        out["required"] = list(dict.fromkeys(out["required"] + list(sch.get("required", []))))
        for pn, ps in sch.get("properties", {}).items():
            out["properties"][pn] = (fname, ps)
        for key, tag in (("oneOf", "oneOf_req"), ("anyOf", "anyOf_req")):
            if key in sch:
                branches = sch[key]
                if all(set(b.keys()) <= {"required"} for b in branches):
                    out[tag] += [b["required"] for b in branches]
                else:
                    out["alts"] = [(fname, b) for b in branches]
                    out["alt_mode"] = key

    def emit_node(self, fname, sch, cid, label):
        fl = self.flatten(fname, sch)
        kind = "ANY"
        t = fl.get("type")
        if t == "string":
            kind = "STRING"
        elif t == "integer":
            kind = "INTEGER"
        elif t == "number":
            kind = "NUMBER"
        elif t == "boolean":
            kind = "BOOLEAN"
        elif t == "array":
            kind = "ARRAY"
        elif t == "object" or fl["properties"]:
            kind = "OBJECT"
            ap = fl.get("additionalProperties")
            if isinstance(ap, dict) and not fl["properties"]:
                kind = "MAP"
        if fl["alts"]:
            kind = "ALT"
        if "enum" in fl and t is None:
            kind = "STRING"
        lines = []
        pre = []
        fields = {}
        fields["name"] = c_str(label)
        fields["kind"] = "MBS_AF_SC_KIND_" + kind
        if fl.get("nullable"):
            fields["nullable"] = "true"
        if "enum" in fl:
            en = [e for e in fl["enum"] if isinstance(e, str)]
            if en:
                ename = "e_" + cid
                pre.append("static const char *const %s[] = {%s, NULL};" % (ename, ", ".join(c_str(e) for e in en)))
                fields["enum_values"] = ename
        if "pattern" in fl:
            p = ere_pattern(fl["pattern"])
            if p is not None:
                fields["pattern"] = c_str(p)
        for k, c in (("minLength", "min_length"), ("maxLength", "max_length"), ("minItems", "min_items"),
                     ("maxItems", "max_items"), ("minProperties", "min_items"), ("maxProperties", "max_items")):
            if k in fl:
                fields[c] = str(int(fl[k]))
        if "minimum" in fl and not isinstance(fl["minimum"], bool):
            fields["minimum"] = repr(float(fl["minimum"]))
            fields["has_min"] = "true"
        if "maximum" in fl and not isinstance(fl["maximum"], bool):
            fields["maximum"] = repr(float(fl["maximum"]))
            fields["has_max"] = "true"
        if kind == "ARRAY" and "items" in fl:
            fields["items"] = "&" + self.emit_inline(fl["_file_items"], fl["items"], label + "[]")
        if kind == "MAP":
            fields["items"] = "&" + self.emit_inline(fl["_file_additionalProperties"], fl["additionalProperties"],
                                                      label + "{}")
        if kind == "OBJECT":
            ap = fl.get("additionalProperties")
            if isinstance(ap, dict):
                fields["items"] = "&" + self.emit_inline(fl["_file_additionalProperties"], ap, label + "{}")
            if fl["properties"]:
                pname = "p_" + cid
                rows = []
                for pn, (pf, ps) in fl["properties"].items():
                    child = self.emit_inline(pf, ps, "%s.%s" % (label, pn))
                    def flag(key):
                        return "true" if ps.get(key) or any(m.get(key) for m in ps.get("allOf", [])
                                                            if isinstance(m, dict)) else "false"
                    rows.append("    {%s, &%s, %s, %s, %s}," % (c_str(pn), child, "true" if pn in fl["required"] else "false",
                                                                flag("readOnly"), flag("writeOnly")))
                rows.append("    {NULL, NULL, false, false, false}")
                pre.append("static const mbs_af_sc_prop_t %s[] = {\n%s\n};" % (pname, "\n".join(rows)))
                fields["props"] = pname
            elif fl["required"]:
                # required names without a property list: keep the names checked
                pname = "p_" + cid
                rows = ["    {%s, NULL, true, false, false}," % c_str(n) for n in fl["required"]]
                rows.append("    {NULL, NULL, false, false, false}")
                pre.append("static const mbs_af_sc_prop_t %s[] = {\n%s\n};" % (pname, "\n".join(rows)))
                fields["props"] = pname
        for tag, field in (("oneOf_req", "one_of"), ("anyOf_req", "any_of")):
            if fl[tag]:
                gnames = []
                for gi, grp in enumerate(fl[tag]):
                    gn = "g_%s_%s_%d" % (cid, field, gi)
                    pre.append("static const char *const %s[] = {%s, NULL};" % (gn, ", ".join(c_str(x) for x in grp)))
                    gnames.append(gn)
                arr = "gs_%s_%s" % (cid, field)
                pre.append("static const mbs_af_sc_req_group_t %s[] = {%s, {NULL}};" %
                           (arr, ", ".join("{%s}" % g for g in gnames)))
                fields[field] = arr
        if kind == "ALT":
            alts = []
            for ai, (af, asch) in enumerate(fl["alts"]):
                alts.append("&" + self.emit_inline(af, asch, "%s|%d" % (label, ai)))
            an = "a_" + cid
            pre.append("static const mbs_af_sc_node_t *const %s[] = {%s, NULL};" % (an, ", ".join(alts)))
            fields["alts"] = an
            fields["alt_exactly_one"] = "true" if fl["alt_mode"] == "oneOf" else "false"
        body = ",\n".join("    .%s = %s" % (k, v) for k, v in fields.items())
        text = "\n".join(pre + ["static const mbs_af_sc_node_t %s = {\n%s\n};" % (cid, body)])
        return text

    # ----- operations
    def resolve_response(self, fname, rcode, resp):
        """Return (status, content type or None, node cid or None, location required)."""
        if "$ref" in resp:
            f, name, _ = self.ref_target(fname, resp["$ref"])
            doc = self.r.load(f)
            resp = doc["components"]["responses"][name]
            fname = f
        ctype, node = None, None
        content = resp.get("content") or {}
        for ct, body in content.items():
            ctype = ct
            node = self.emit_inline(fname, body["schema"], "response %s" % rcode)
            break
        loc = False
        h = resp.get("headers") or {}
        if "Location" in h:
            loc = bool(h["Location"].get("required"))
        return ctype, node, loc

    def operations(self, api, fname):
        doc = self.r.load(fname)
        server = doc["servers"][0]["url"]
        m = re.match(r"\{apiRoot\}/([^/]+)/(v\d+)$", server)
        api_name, api_ver = m.group(1), m.group(2)
        ops = []
        cbs = []
        for path, item in doc["paths"].items():
            for method, op in item.items():
                if method == "parameters":
                    continue
                if api in ONLY_OPS and op["operationId"] not in ONLY_OPS[api]:
                    continue
                query = []
                for prm in op.get("parameters") or []:
                    if prm.get("in") != "query":
                        continue
                    node = None
                    if "content" in prm:
                        for _, body in prm["content"].items():
                            node = self.emit_inline(fname, body["schema"], "%s query %s" % (op["operationId"], prm["name"]))
                            break
                    query.append((prm["name"], bool(prm.get("required")), node))
                rb = op.get("requestBody")
                req_ct, req_node, req_required = None, None, False
                if rb:
                    for ct, body in rb["content"].items():
                        req_ct = ct
                        req_node = self.emit_inline(fname, body["schema"], "%s request" % op["operationId"])
                        break
                    req_required = bool(rb.get("required"))
                resps = []
                for code, resp in op["responses"].items():
                    ctype, node, loc = self.resolve_response(fname, code, resp)
                    status = 0 if code == "default" else int(code)
                    resps.append((status, ctype, node, loc))
                ops.append(dict(api=api, api_name=api_name, api_ver=api_ver, op_id=op["operationId"],
                                method=method.upper(), path=path, req_ct=req_ct, req_node=req_node,
                                req_required=req_required, resps=resps, query=query))
                for cbn, cb in (op.get("callbacks") or {}).items():
                    for expr, citem in cb.items():
                        for cm, cop in citem.items():
                            ct, nd = None, None
                            for cct, body in cop["requestBody"]["content"].items():
                                ct = cct
                                nd = self.emit_inline(fname, body["schema"], "%s notification" % cbn)
                                break
                            codes = [int(c) if c != "default" else 0 for c in cop["responses"].keys()]
                            cbs.append(dict(api=api, name=cbn, op_id=op["operationId"], expr=expr, method=cm.upper(),
                                            ct=ct, node=nd, codes=codes))
        return ops, cbs


def snake(s):
    s = re.sub(r"([a-z0-9])([A-Z])", r"\1_\2", s)
    s = re.sub(r"([A-Z]+)([A-Z][a-z])", r"\1_\2", s)
    return s.upper()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cache", default=os.path.expanduser("~/.local/share/standards/3gpp"))
    ap.add_argument("--fallback", required=True, help="directory with the OpenAPI files that are not in the cache")
    ap.add_argument("--out-dir", required=True)
    args = ap.parse_args()
    res = Resolver(args.cache, args.fallback)
    g = Gen(res)
    g.done = set()
    all_ops, all_cbs = [], []
    for api, f, spec, rel, ver in ROOTS:
        ops, cbs = g.operations(api, f)
        all_ops += ops
        all_cbs += cbs

    hdr = []
    hdr.append("/* Generated by gen/gen-schemas.py from the OpenAPI files of the 3GPP specifications; do not edit. */")
    hdr.append("#ifndef MBS_AF_SC_GENERATED_H")
    hdr.append("#define MBS_AF_SC_GENERATED_H")
    hdr.append("")
    hdr.append("#ifdef __cplusplus\nextern \"C\" {\n#endif\n")
    hdr.append("typedef enum mbs_af_sc_op_id_e {")
    for i, o in enumerate(all_ops):
        hdr.append("    MBS_AF_SC_OP_%s_%s = %d," % (TAGS[o["api"]], snake(o["op_id"]), i))
    hdr.append("    MBS_AF_SC_OP_COUNT = %d" % len(all_ops))
    hdr.append("} mbs_af_sc_op_id_t;\n")
    hdr.append("typedef enum mbs_af_sc_cb_id_e {")
    for i, c in enumerate(all_cbs):
        hdr.append("    MBS_AF_SC_CB_%s_%s = %d," % (TAGS[c["api"]], snake(c["name"]), i))
    hdr.append("    MBS_AF_SC_CB_COUNT = %d" % len(all_cbs))
    hdr.append("} mbs_af_sc_cb_id_t;\n")
    hdr.append("#ifdef __cplusplus\n}\n#endif\n")
    hdr.append("#endif /* MBS_AF_SC_GENERATED_H */")

    c = []
    c.append("/* Generated by gen/gen-schemas.py from the OpenAPI files of the 3GPP specifications; do not edit.")
    c.append(" * Sources:")
    for api, f, spec, rel, ver in ROOTS:
        c.append(" *   TS %s V%s: %s" % (spec, ver, f))
    others = sorted(k for k in res.paths if k not in {r[1] for r in ROOTS})
    for k in others:
        c.append(" *   referenced: %s (%s)" % (k, os.path.relpath(res.paths[k], args.cache) if res.paths[k].startswith(args.cache) else "open5gs support/standard"))
    c.append(" */")
    c.append('#include "mbs-af-sc-schema.h"')
    c.append('#include "mbs-af-sc-generated.h"')
    c.append("")
    for cid in g.fwd:
        c.append("static const mbs_af_sc_node_t %s;" % cid)
    c.append("")
    for cid, text in g.node_defs:
        c.append(text)
        c.append("")

    def resp_table(o):
        rows = []
        for status, ctype, node, loc in o["resps"]:
            rows.append("    {%d, %s, %s, %s}," % (status, c_str(ctype) if ctype else "NULL",
                                                  "&" + node if node else "NULL", "true" if loc else "false"))
        rows.append("    {-1, NULL, NULL, false}")
        return rows

    for i, o in enumerate(all_ops):
        c.append("static const mbs_af_sc_response_t r_op%d[] = {\n%s\n};" % (i, "\n".join(resp_table(o))))
        if o["query"]:
            rows = ["    {%s, %s, %s}," % (c_str(n), "true" if rq else "false", "&" + nd if nd else "NULL")
                    for n, rq, nd in o["query"]]
            rows.append("    {NULL, false, NULL}")
            c.append("static const mbs_af_sc_param_t q_op%d[] = {\n%s\n};" % (i, "\n".join(rows)))
    c.append("")
    c.append("const mbs_af_sc_op_t mbs_af_sc_ops[MBS_AF_SC_OP_COUNT] = {")
    for i, o in enumerate(all_ops):
        c.append("    {.id = MBS_AF_SC_OP_%s_%s, .api = %s, .operation_id = %s, .api_name = %s, .api_version = %s,"
                 % (TAGS[o["api"]], snake(o["op_id"]), c_str(o["api"]), c_str(o["op_id"]), c_str(o["api_name"]),
                    c_str(o["api_ver"])))
        c.append("     .method = %s, .path = %s, .request_content_type = %s, .request_body = %s,"
                 % (c_str(o["method"]), c_str(o["path"]), c_str(o["req_ct"]) if o["req_ct"] else "NULL",
                    "&" + o["req_node"] if o["req_node"] else "NULL"))
        c.append("     .request_body_required = %s, .responses = r_op%d, .query_params = %s}," %
                 ("true" if o["req_required"] else "false", i, "q_op%d" % i if o["query"] else "NULL"))
    c.append("};")
    c.append("")
    for i, cb in enumerate(all_cbs):
        c.append("static const int cbcodes%d[] = {%s, -1};" % (i, ", ".join(str(x) for x in cb["codes"])))
    c.append("const mbs_af_sc_callback_t mbs_af_sc_callbacks[MBS_AF_SC_CB_COUNT] = {")
    for i, cb in enumerate(all_cbs):
        c.append("    {.id = MBS_AF_SC_CB_%s_%s, .api = %s, .name = %s, .operation_id = %s, .uri_expression = %s,"
                 % (TAGS[cb["api"]], snake(cb["name"]), c_str(cb["api"]), c_str(cb["name"]), c_str(cb["op_id"]),
                    c_str(cb["expr"])))
        c.append("     .method = %s, .content_type = %s, .body = %s, .response_codes = cbcodes%d},"
                 % (c_str(cb["method"]), c_str(cb["ct"]) if cb["ct"] else "NULL", "&" + cb["node"] if cb["node"] else "NULL", i))
    c.append("};")
    c.append("")

    os.makedirs(args.out_dir, exist_ok=True)
    with open(os.path.join(args.out_dir, "mbs-af-sc-generated.h"), "w") as fh:
        fh.write("\n".join(hdr) + "\n")
    with open(os.path.join(args.out_dir, "mbs-af-sc-generated.c"), "w") as fh:
        fh.write("\n".join(c) + "\n")
    print("operations: %d, callbacks: %d, schema nodes: %d" % (len(all_ops), len(all_cbs), len(g.node_defs)))


if __name__ == "__main__":
    main()
