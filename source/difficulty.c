#include "difficulty.h"

Difficulty g_difficulties[DIFFICULTIES] = {
	{ "Safe",
	  "The game can be saved any time. However, as in the case of SCP Objects, a Safe classification does not mean that "
	  "handling it does not pose a threat.",
	  false, false, false, SAVE_ANYWHERE, FACTORS_EASY, { 120, 150, 50 } },
	{ "Euclid",
	  "In Euclid difficulty, saving is only allowed at specific locations marked by lit up computer screens. Euclid-class "
	  "objects are inherently unpredictable, so that reliable containment is not always possible.",
	  false, false, false, SAVE_ON_SCREENS, FACTORS_NORMAL, { 200, 200, 0 } },
	{ "Keter",
	  "Keter-class objects are considered the most dangerous ones in Foundation containment. The same can be said for this "
	  "difficulty level: the SCPs are more aggressive, and you have only one life - when you die, the game is over.",
	  true, true, false, SAVE_ON_QUIT, FACTORS_HARD, { 200, 0, 0 } },
	{ "Custom", "", false, true, true, SAVE_ANYWHERE, FACTORS_EASY, { 255, 255, 255 } },
};
int g_difficultyIndex;
