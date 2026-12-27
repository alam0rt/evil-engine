"""How loud a sound is on each side, from where it is, see include/better_sound.h."""
HEADERS = ['better_sound.h']
PATCHES = [
    ('sound.cc', '    if (at > -160 && at < 480) {', '    if (better_sound_place(&left, &right, volume, at, stereo, effectVolume)) return;\n    if (at > -160 && at < 480) {', 1),
    ('sound.cc', '    SpuSetVoiceAttr(&voiceAttr);\n', '    SpuSetVoiceAttr(&voiceAttr);\n    better_sound_voice(voice);\n', 1),
    ('sound.cc', '        SpuSetVoiceVolume(voice, v.left, v.right);\n', '        SpuSetVoiceVolume(voice, v.left, v.right);\n        better_sound_voice(voice);\n', 1),
    ('entity.cc', '    return PlaySoundEffect(id, WorldX() - cam, 0);',
     '    better_sound_height(WorldY() - ScrollY(this));\n    s32 voice = PlaySoundEffect(id, WorldX() - cam, 0);\n    better_sound_height(SOUND_MIDDLE);\n    return voice;', 1),
    ('entity.cc', '    SetVoicePanning(voice, WorldX() - cam);',
     '    better_sound_height(WorldY() - ScrollY(this));\n    SetVoicePanning(voice, WorldX() - cam);\n    better_sound_height(SOUND_MIDDLE);', 1),
]
