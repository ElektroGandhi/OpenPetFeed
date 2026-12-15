"""Constants of the OpenPetFeed integration (OpenCatFeed feeder hub, API v1)."""

DOMAIN = "openpetfeed"
MIN_API = 1                     # /api/info "api" the integration understands
SCAN_SECONDS = 15               # /api/state every 15 s; the rest only when its "v" changed
REQUEST_TIMEOUT = 10

CONF_TOKEN = "token"
# options: litter box entities per animal ("litter_<pet>_last_use", "_weight", "_stay")
LITTER_KEYS = ("last_use", "weight", "stay")
LITTER_FRESH_S = 120            # an attribute/stay value counts for a visit only if it changed this recently
LITTER_WEIGH_WINDOW_S = 600     # a weighing belongs to a visit if it ended within 10 min of it

PETS_MAX = 4
SERVICE_TARE = "tare"
SERVICE_SET_TARGET = "set_target"
SERVICE_FILL_TARGET = "fill_target"
SERVICE_MED_GIVEN = "med_given"
SERVICE_LITTER_VISIT = "litter_visit"
