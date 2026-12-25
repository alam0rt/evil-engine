"""A picture that was saved while its sprite is on the screen, see include/own_files.h."""
HEADERS = ['own_files.h']
PATCHES = [
    ('entity.cc', 'void Entity::Place() {\n', 'void Entity::Place() {\n    if (g_ownSaved && own_saved(sprite.pixels)) { changed = paletteChanged = 1; aheadSprite = 0; }\n', 1),
]
