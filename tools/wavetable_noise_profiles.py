"""Offline Q15 noise contours and non-resonant colour; no runtime math tables."""
import math


def encode_noise(spec):
    decay, release, sustain = (spec[k] for k in ('decay_s', 'release_s', 'sustain'))
    hp, lp = spec.get('highpass_hz', 0), spec.get('lowpass_hz', 0)
    if not (all(type(x) in (int, float) and math.isfinite(x) for x in (decay, release, sustain, hp, lp))
            and .001 <= decay <= 8 and .001 <= release <= 8 and 0 <= sustain <= 1
            and 0 <= hp <= 16000 and 0 <= lp <= 18000 and (not hp or not lp or hp < lp)):
        raise ValueError('invalid bounded noise contour/colour')
    pole = lambda seconds: round(math.exp(-32 / (44100 * seconds)) * 32768)
    colour = lambda hz: round((1 - math.exp(-2 * math.pi * hz / 44100)) * 32768) if hz else 0
    return dict(noise_decay=pole(decay), noise_release=pole(release), noise_sustain=round(sustain * 32767),
                noise_hp=colour(hp), noise_lp=colour(lp), noise_color=2 if hp and lp else 1 if hp else -1 if lp else 0)


def profile(decay, release=.035, sustain=0, hp=0, lp=4500):
    return dict(decay_s=decay, release_s=release, sustain=sustain, highpass_hz=hp, lowpass_hz=lp)


def public_profile(index):
    if index >= 19 or index == 14:
        return {}  # Dedicated circuits and continuous ATMO retain their own noise.
    if index < 4:
        return encode_noise(profile(1.2, .25, .16 if index == 1 else .06, 300, 4200))
    if index in (6, 8, 9, 11):
        return encode_noise(profile({6:.045, 8:.035, 9:.09, 11:.18}[index], .035, .04 if index == 11 else 0,
                                    600 if index == 9 else 0, 2500 if index == 11 else 5000))
    if index == 17:return encode_noise(profile(.012, .018, hp=900, lp=6000))
    if index == 18:return encode_noise(profile(.28, .10, hp=2000, lp=11500))
    return encode_noise(profile(.035, .025, lp=3500))


def c_noise_fields(values):
    return (f'.noise_decay={values.get("noise_decay", 0)}u,.noise_release={values.get("noise_release", 0)}u,'
            f'.noise_sustain={values.get("noise_sustain", 0)},.noise_color={values.get("noise_color", 0)},'
            f'.noise_band={{{values.get("noise_hp", 0)},{values.get("noise_lp", 0)}}}')
