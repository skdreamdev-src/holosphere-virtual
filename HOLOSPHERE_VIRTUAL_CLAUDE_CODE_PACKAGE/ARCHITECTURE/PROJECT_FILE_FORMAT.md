# Project File Format — Initial JSON Contract

Schema version is mandatory. Unknown major schema versions must not be loaded as if compatible.

```json
{
  "schema_version": "1.0.0",
  "project_id": "UUID",
  "name": "Double Slit Study",
  "units": "SI",
  "components": [
    {
      "id": "UUID",
      "type_id": "source.coherent_gaussian",
      "transform": {
        "position_m": [0.0, 0.0, 0.0],
        "rotation_deg": [0.0, 0.0, 0.0]
      },
      "parameters": {
        "wavelength_m": 532e-9,
        "beam_waist_m": 0.0005
      }
    }
  ],
  "experiments": [],
  "asset_refs": [],
  "metadata": {
    "created_utc": "ISO-8601",
    "modified_utc": "ISO-8601",
    "application_version": "semver"
  }
}
```

The example is illustrative. Validate types, bounds, finite numeric values, IDs, path safety and schema version. Never deserialize arbitrary executable content.
