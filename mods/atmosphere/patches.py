"""How fast Klaymen falls from space and steers on the way, see include/atmosphere.h. Nothing changes elsewhere."""
HEADERS = ['atmosphere.h']
PATCHES = [
    ('player.cc', '        fy += velY;\n    } else {\n        fy += driftY << 16;\n',
     '        velY = fall_speed(velY, WorldY(), pInput->held);\n        fy += velY;\n    } else {\n        fy += driftY << 16;\n', 1),
    ('player.cc', '    fx += carryX;\n    velX = 0;\n    if (drifting) fx += push << 16;\n',
     '    carryX = fall_steer(carryX, WorldY(), pInput->held);\n    fx += carryX;\n    velX = 0;\n    if (drifting) fx += push << 16;\n', 1),
]
