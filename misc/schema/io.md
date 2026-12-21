```sh
python3 fgd2json.py base.fgd halflife2.fgd -o ./ --compact --name schema.json
```

```
  [base.fgd + halflife2.fgd]
              │
         fgd2json.py
              ▼
         schema.json ──────────────┬─────────────────────────┐
              │                    │                         │
              ▼                    ▼                         ▼
   Flow 1: bsp2json.py      Flow 2: retro_editor      validate_map.py
   (HL2 .bsp -> .json)      (Create / Edit .json)     (Schema & I/O check)
              │                    │                         │
              └──────────┬─────────┘                         │
                         ▼                                   │
               Canonical Map JSON v1 ◄───────────────────────┘
                         │
              retro_compiler (JsonParser -> LumpPacker)
                         ▼
               Compiled .bvh (RBVH v12)
                         │
              Engine (MapLoader -> World::FireLogicEvent -> Entity::AcceptInput)
```