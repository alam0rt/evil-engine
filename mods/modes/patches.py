"""One place where a mode makes its player, and one where its things are kept from the original's list. See include/modes.h."""
HEADERS = ['modes.h']
PATCHES = [
    # As title-menu leaves it.
    ('gamestate.cc', '    } else if (level.Flags() & LEVEL_FINN) {',
     '    } else if ((e = (Entity *)mode_player(this)) != 0) {\n        look.x = look.y = 0;\n        lead.x = lead.y = 0;\n        lookAhead = 0;\n        player = e;\n'
     '        PlaceCamera(0, 0);\n    } else if (level.Flags() & LEVEL_FINN) {', 1),
    ('gamestate.cc', '        SpawnDef *def = n->item;\n        switch (def->layer) {\n        case 1:\n            switch (def->type) {\n            case 5: def->type = 112; break;',
     '        SpawnDef *def = n->item;\n        if (mode_thing(def)) {\n            n = n->next;\n            continue;\n        }\n'
     '        switch (def->layer) {\n        case 1:\n            switch (def->type) {\n            case 5: def->type = 112; break;', 1),
]
