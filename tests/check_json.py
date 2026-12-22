# Parses report.cpp's JSON output with a standard parser and checks the schema.
import json
import sys

lines = open(sys.argv[1], encoding="utf-8").read().splitlines()
nasty, plain = (json.loads(line) for line in lines)

expected_label = 'q"b\\n\n\t\x01\x1f/\u00e9\U0001F600'
assert [r["label"] for r in nasty["reasons"]] == [expected_label] * 2
assert [r["count"] for r in nasty["reasons"]] == [130000, 240000]

assert plain["schema_version"] == 1
assert plain == {
    "schema_version": 1, "evaluated": 1000000, "accepted": 630000, "rejected": 370000, "invalid": 0,
    "reasons": [{"index": 0, "label": "closed", "count": 130000},
                {"index": 1, "label": "too tall", "count": 240000}],
}
print("json ok")
