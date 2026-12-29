"""Validate the JSON document on stdin against components.schemas.<name> of an OpenAPI YAML file.
usage: openapi_validate.py <yaml file> <schema name> <root of the 3GPP file cache>
Prints a JSON list of error messages; exit 0 valid, 1 invalid, 3 PyYAML or jsonschema missing."""
import glob
import json
import os
import sys

try:
    import yaml
    from jsonschema import Draft202012Validator
    from referencing import Registry, Resource
    from referencing.jsonschema import DRAFT202012
except ImportError as err:
    sys.stderr.write("missing module: %s\n" % err)
    sys.exit(3)

path, name, root = sys.argv[1], sys.argv[2], sys.argv[3]


def load(p):
    with open(p, encoding="utf-8") as f:
        return yaml.safe_load(f)


def fix(node):
    """OpenAPI 3.0 to JSON Schema: nullable becomes a type union, the rest is shared."""
    if isinstance(node, dict):
        if node.get("nullable") is True and "type" in node:
            t = node["type"]
            node["type"] = (t if isinstance(t, list) else [t]) + ["null"]
        for v in node.values():
            fix(v)
    elif isinstance(node, list):
        for v in node:
            fix(v)
    return node


def other_file(uri):
    base = os.path.basename(uri.split("#")[0])
    here = os.path.join(os.path.dirname(path), base)
    if os.path.exists(here):
        return here
    found = sorted(glob.glob(os.path.join(root, "*", "*", base)))
    if not found:
        raise FileNotFoundError(base)
    return found[-1]


def retrieve(uri):
    return Resource.from_contents(fix(load(other_file(uri))), default_specification=DRAFT202012)


registry = Registry(retrieve=retrieve)
doc = fix(load(path))
schema = {"$ref": "#/components/schemas/" + name, "components": doc["components"]}
validator = Draft202012Validator(schema, registry=registry)
errors = sorted("%s: %s" % ("/".join(str(p) for p in e.absolute_path), e.message[:300]) for e in validator.iter_errors(json.load(sys.stdin)))
print(json.dumps(errors))
sys.exit(1 if errors else 0)
