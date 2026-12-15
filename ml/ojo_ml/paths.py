"""Repository paths used by the ML tools."""
import pathlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
WEIGHTS_H = ROOT / "core" / "include" / "ojo" / "cnn_weights.h"
MODELS = ROOT / "models"
FIXTURES = ROOT / "tests" / "fixtures"
DATA = ROOT / "data"
