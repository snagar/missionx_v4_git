#!/usr/bin/env python3
# =====================================================================================
# tools/convert_v3_medevac.py
# Developer: Snagar.Dev
#
# Role:
#   build 84: makes assets/templates/medevac.json (the v4 Medevac data) from a v3 template
#   (template_blank_4_ui.xml, v26.11.1): the accident scenarios, their road / trail filters,
#   the 3D accident scenes and the object pools they draw from. Run it again when the v3
#   template changes; the JSON is what v4 reads (and what a user may edit later).
#
#   Usage: python3 tools/convert_v3_medevac.py <v3 template.xml> <out.json>
#
#   v3 -> v4:
#     <scenario id title weight plane_types list min_valid_flight_legs>story</scenario>
#       -> scenarios[]: id, title, weight, plane_types, story, pickup (road/trail, filter,
#          scene sets), calls (min..max, from "|count=2-3")
#     <scn_filter_*_db><f>c.name in ('a','b')</f>   -> filters[name]: the OSM classes
#     <acc_*><display_object random_tag relative_pos_bearing_deg_distance_mt="{vec}+B|D"
#              replace_heading_psi="{vec}+H|S" replace_roll optional="N%">
#       -> scenes[name]: variants, each a list of objects (the target marker is left out:
#          v4 draws its own rings)
#     <osm_* ><obj3d file_name=...>                  -> pools[name]: object paths
# =====================================================================================

import json
import re
import sys
import xml.etree.ElementTree as ET

VEC_RE = re.compile(r"^\{vec\}\s*\+\s*(-?\d+(?:\.\d+)?)\s*\|\s*(-?\d+(?:\.\d+)?)$")


def read_root(path):
    text = open(path, encoding="utf-8").read()
    text = re.sub(r"<\?xml[^>]*\?>", "", text)
    return ET.fromstring("<ROOT>" + text + "</ROOT>")   # v3 files hold <TEMPLATE> and <MAPPING>


def vec_pair(text):
    found = VEC_RE.match((text or "").strip())
    return (float(found.group(1)), float(found.group(2))) if found else None


def classes_of(filter_text):
    return re.findall(r"'([a-z_]+)'", filter_text or "")


def main():
    if len(sys.argv) != 3:
        print(__doc__ if __doc__ else "usage: convert_v3_medevac.py <template.xml> <out.json>")
        return 2
    root = read_root(sys.argv[1])

    # pools: any element whose children are all <obj3d>
    pools = {}
    for element in root.iter():
        children = list(element)
        if children and all(child.tag == "obj3d" for child in children):
            files = [child.get("file_name", "").strip() for child in children if child.get("file_name", "").strip()]
            if files:
                pools.setdefault(element.tag, [])
                pools[element.tag] += [name for name in files if name not in pools[element.tag]]

    # scenes: <acc_*> anywhere (a name used twice = two variants, e.g. mirrored)
    scenes = {}
    used_pools = set()
    for element in root.iter():
        if not element.tag.startswith("acc_"):
            continue
        objects = []
        for item in element:
            if item.tag != "display_object" or item.get("target_marker_b") == "yes":
                continue
            pool = item.get("random_tag", "")
            place = vec_pair(item.get("relative_pos_bearing_deg_distance_mt"))
            if not pool or place is None:
                continue
            used_pools.add(pool)
            entry = {"name": item.get("name", ""), "pool": pool, "bearing": place[0], "distance_m": place[1]}
            heading = vec_pair(item.get("replace_heading_psi"))
            if heading is not None:
                entry["heading"] = heading[0]
                entry["heading_spread"] = heading[1]
            if item.get("replace_roll"):
                entry["roll"] = float(item.get("replace_roll"))
            optional = (item.get("optional") or "").strip().rstrip("%")
            if optional:
                entry["chance"] = int(optional)
            objects.append(entry)
        if objects:
            scenes.setdefault(element.tag, []).append(objects)

    template = root.find("TEMPLATE")

    # filters: scn_filter_<name>_db
    filters = {}
    for element in template:
        found = re.match(r"^scn_filter_(.+)_db$", element.tag)
        if found:
            first = element.find("f")
            filters[found.group(1)] = classes_of(first.text if first is not None else "")

    # the scenario legs: scn_acc_* (and a set of legs for "count")
    def pickup_of(leg):
        where = leg.find("expected_location")
        props = dict(part.split("=", 1) for part in (where.get("location_properties", "") if where is not None else "").split("|") if "=" in part)
        db_tag = props.get("db_tag", "")
        found = re.match(r"^scn_filter_(.+)_db$", db_tag)
        sets = leg.find("display_object_set")
        return {
            "way": props.get("osm_type", "road"),
            "filter": found.group(1) if found else "",
            "scenes": [name.strip() for name in (sets.get("set_name", "") if sets is not None else "").split(",") if name.strip()],
        }

    legs = {element.tag: element for element in template if element.tag.startswith("scn_")}

    scenarios = []
    group = template.find("scenarios")
    for item in group.findall("scenario") if group is not None else []:
        parts = [part.strip() for part in item.get("list", "").split(",") if part.strip()]
        first = parts[0].split("|") if parts else [""]
        calls = [1, 1]
        for option in first[1:]:
            if option.startswith("count="):
                low, _, high = option[len("count="):].partition("-")
                calls = [int(low), int(high or low)]
        leg = legs.get(first[0])
        if leg is None:
            continue
        if leg.get("is_set_of_flight_legs") == "yes":
            leg = leg.find("leg")   # its first leg is the call; the second the hospital
        scenarios.append({
            "id": item.get("id", ""),
            "title": item.get("title", ""),
            "weight": int(item.get("weight", "0") or 0),
            "plane_types": [name.strip() for name in item.get("plane_types", "").split(",") if name.strip()],
            "story": " ".join(line.strip() for line in (item.text or "").strip().splitlines()),
            "pickup": pickup_of(leg),
            "calls": calls,
        })

    pools = {name: files for name, files in pools.items() if name in used_pools or name == "ambulance_select"}
    data = {
        "format": 1,
        "about": "Mission-X v4 Medevac data, made from the v3 template by tools/convert_v3_medevac.py",
        "hospital_scene": [[{"name": "ambulance", "pool": "ambulance_select", "bearing": 180.0, "distance_m": 25.0,
                             "heading": 0.0, "heading_spread": 20.0}]],
        "scenarios": scenarios,
        "filters": filters,
        "scenes": scenes,
        "pools": pools,
    }
    with open(sys.argv[2], "w", encoding="utf-8") as output:
        json.dump(data, output, indent=1)
        output.write("\n")
    print(f"{len(scenarios)} scenarios, {len(filters)} filters, {len(scenes)} scenes, {len(pools)} pools")
    return 0


if __name__ == "__main__":
    sys.exit(main())
