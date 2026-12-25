"""Same native RPE regression with Stop confirmation disabled."""
from .rpe_workout_screenshot import rpe_cases, prepare, run, compare


def cases(fixtures):
    yield from rpe_cases(False)
