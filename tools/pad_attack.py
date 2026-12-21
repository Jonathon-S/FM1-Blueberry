"""Authored PAD onset defaults; never a runtime constraint on user edits."""
import math

def seconds(knob):
    return .001 * 10000 ** (knob / 127)

def knob_for(seconds_):
    return max(0, min(127, math.ceil(127 * math.log(seconds_ / .001, 10000))))

def slower(previous, selector):
    # Keep each sound's relative articulation, with a soft minimum and no ten-second ramps.
    target = max(previous + .35, previous * 1.45, .65 + .07 * (selector % 5))
    if target > 4:
        raise ValueError('PAD attack needs an individual musical review above four seconds')
    knob = knob_for(target)
    return knob, seconds(knob)

FACTORY_KNOBS = tuple(knob_for(s) for s in (.85, 1.55, .72, 1.15))
