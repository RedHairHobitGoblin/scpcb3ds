#include "use.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "achv.h"
#include "audio.h"
#include "body.h"
#include "events.h"
#include "hud.h"
#include "items.h"
#include "npc.h"
#include "pd.h"
#include "player.h"
#include "scp294.h"
#include "wear.h"

#define P g_player
#define FRAMES(dt) ((dt) * 70.0f)

Use g_use;

static float frand(float lo, float hi) { return lo + (hi - lo) * (rand() / (float)RAND_MAX); }
static int irand(int lo, int hi) { return lo + rand() % (hi - lo + 1); }

#define MSG_1123 \
	"Subject D-9341 was shot dead after attempting to attack a member of Nine-Tailed Fox. Surveillance tapes show that the " \
	"subject had been wandering around the site approximately 9 minutes prior, shouting the phrase \"get rid of the four " \
	"pests\" in chinese. SCP-1123 was found in [REDACTED] nearby, suggesting the subject had come into physical contact with " \
	"it. How exactly SCP-1123 was removed from its containment chamber is still unknown."

void useReset(void)
{
	memset(&g_use, 0, sizeof(g_use));
	g_use.slot = -1;
	for (int i = 0; i < 7; i++) g_use.chan[i] = -1;
}

void useSave(FILE* f) { fwrite(&g_use, sizeof(g_use), 1, f); }

bool useRestore(FILE* f)
{
	if (fread(&g_use, sizeof(g_use), 1, f) != 1) return false;
	g_use.slot = -1;
	for (int i = 0; i < 7; i++) g_use.chan[i] = -1;
	return true;
}

static void nostalgia(int lo, int hi)
{
	char snd[40];
	snprintf(snd, sizeof(snd), "scp/1162/nostalgiacancer%d", irand(lo, hi));
	sfxPlay(snd, 1.0f);
}

static bool is(const char* t, const char* a) { return !strcmp(t, a); }
static bool isHazmat(const char* t) { return !strncmp(t, "hazmatsuit", 10); }
static bool isVest(const char* t) { return is(t, "vest") || is(t, "finevest"); }
static bool is1499(const char* t) { return is(t, "scp1499") || is(t, "super1499"); }
static bool isRadio(const char* t) { return strstr(t, "radio") != NULL; }
static bool isFirstAid(const char* t) { return is(t, "firstaid") || is(t, "finefirstaid") || is(t, "firstaid2"); }

static bool carrying(bool (*test)(const char*))
{
	for (int s = 0; s < INV_SLOTS; s++)
		if (g_items.inv[s] >= 0 && test(itemsTemp(s))) return true;
	return false;
}

static void die(const char* msg)
{
	bodyDeathMessage(msg);
	g_body.deathTimer = 1;
}

static void touch1123(World* w)
{
	if (g_wear.ring714) return;
	sfxPlay("scp/1123/touch", 1.0f);
	if (eventsTouch1123(w, P.pos)) {
		g_body.lightFlash = 3;
		return;
	}
	g_body.lightFlash = 7;
	die(MSG_1123);
}

void usePickUp(World* w, int item)
{
	const ItemTemplate* t = &g_items.tpl[g_items.items[item].tpl];
	const char* k = t->tempname;
	if (g_wear.hazmat) {
		hudMessage("You cannot pick up any items while wearing a hazmat suit.", 5);
		return;
	}
	if (itemsFreeSlot() < 0) {
		hudMessage("You cannot carry any more items.", 5);
		return;
	}
	if (is(k, "1123")) {
		touch1123(w);
		return;
	}
	if (is(k, "veryfinevest")) {
		hudMessage("The vest is too heavy to pick up.", 6);
		return;
	}
	if (isHazmat(k) || isVest(k)) {
		if (carrying(isHazmat) && carrying(isHazmat) == isHazmat(k)) {
			hudMessage("You are not able to wear two hazmat suits at the same time.", 5);
			return;
		}
		if (isVest(k) && carrying(isVest)) {
			hudMessage("You are not able to wear two vests at the same time.", 5);
			return;
		}
		if (carrying(isVest) || carrying(isHazmat)) {
			hudMessage("You are not able to wear a vest and a hazmat suit at the same time.", 5);
			return;
		}
	}
	if (is(k, "killbat")) {
		g_body.lightFlash = 1;
		sfxPlay("room/intro/light3", 1.0f);
		die("Subject D-9341 found dead inside SCP-914's output booth next to what appears to be an ordinary nine-volt battery. The "
		    "subject is covered in severe electrical burns, and assumed to be killed via an electrical shock caused by the "
		    "battery. The battery has been stored for further study.");
	} else if (is(k, "scp148") || is(k, "scp148ingot")) achvGive(ACHV_148);
	else if (is(k, "scp513")) achvGive(ACHV_513);
	else if (is(k, "scp860")) achvGive(ACHV_860);
	else if (is(k, "key6")) achvGive(ACHV_OMNI);
	else if (is(t->name, "s-nav navigator ultimate")) achvGive(ACHV_SNAV);
	else if (isFirstAid(k)) g_items.items[item].state = 0;
	int slot = itemsFreeSlot();
	if (!itemsPickUp(item)) return;
	char msg[96];
	snprintf(msg, sizeof(msg), "Picked up %s.", itemsSlotName(slot));
	hudMessage(msg, 3);
	if (isHazmat(k) || isVest(k)) {
		g_items.invState[slot] = 0;
		g_use.slot = slot;
	}
}

void useDrop(World* w, int slot)
{
	const char* k = itemsTemp(slot);
	if (!k[0]) return;
	if (g_wear.hazmat) {
		hudMessage("You cannot drop any items while wearing a hazmat suit.", 5);
		return;
	}
	if (isVest(k) && wearIsWorn(slot)) {
		hudMessage("Press USE on this item to take it off.", 5);
		return;
	}
	if (is1499(k) && g_wear.mask1499) {
		hudMessage("Press USE on this item to take it off.", 5);
		return;
	}
	float eye[3] = { P.pos[0], P.pos[1] + 0.3f, P.pos[2] };
	itemsDrop(slot, eye, P.yaw);
}

void useCancel(void)
{
	if (g_use.slot < 0) return;
	const char* k = itemsTemp(g_use.slot);
	if (isFirstAid(k) || isVest(k) || isHazmat(k) || is1499(k)) g_items.invState[g_use.slot] = 0;
	g_use.slot = -1;
}

static float useRate(const char* k)
{
	if (isFirstAid(k)) return 1 / 5.0f;
	if (isHazmat(k)) return 1 / 4.0f;
	if (is(k, "vest")) return 1 / 2.0f;
	if (is(k, "finevest")) return 1 / 2.5f;
	return is1499(k) ? 1.0f : 0;
}

float useProgress(void) { return g_use.slot >= 0 ? g_items.invState[g_use.slot] / 100 : -1; }

static void goggles(int slot, int level)
{
	if (g_wear.mask1499) {
		hudMessage("You need to take off SCP-1499 in order to put on the goggles.", 5);
		return;
	}
	if (g_wear.hazmat) {
		hudMessage("You need to take off the hazmat suit in order to put on the goggles.", 5);
		return;
	}
	bool off = g_wear.nvg == level;
	if (!off) wearSet(W_GASMASK, -1, 0);
	wearSet(W_NVG, slot, off ? 0 : level);
	hudMessage(off ? "You removed the goggles." : "You put on the goggles.", 5);
}

static void gasMask(int slot, int level)
{
	if (g_wear.mask1499) {
		hudMessage("You need to take off SCP-1499 in order to put on the gas mask.", 5);
		return;
	}
	if (g_wear.hazmat) {
		hudMessage("You need to take off the hazmat suit in order to put on the gas mask.", 5);
		return;
	}
	bool off = g_wear.gasMask != 0;
	if (!off) wearSet(W_NVG, -1, 0);
	wearSet(W_GASMASK, slot, off ? 0 : level);
	hudMessage(off ? "You removed the gas mask." : level == 2 ? "You put on the gas mask and you can breathe easier."
	                                                           : "You put on the gas mask.", 5);
}

static void firstAidDone(int slot)
{
	const char* k = itemsTemp(slot);
	if (is(k, "finefirstaid")) {
		P.bloodloss = 0;
		P.injuries = fmaxf(0, P.injuries - 2);
		hudMessage(P.injuries == 0 ? "You bandaged the wounds and took a painkiller. You feel fine."
		           : P.injuries > 1 ? "You bandaged the wounds and took a painkiller, but you were not able to stop the bleeding."
		                            : "You bandaged the wounds and took a painkiller, but you still feel sore.", 5);
		itemsClearSlot(slot);
		return;
	}
	P.bloodloss = fmaxf(0, P.bloodloss - irand(10, 20));
	const char* msg;
	if (P.injuries >= 2.5f) {
		msg = "The wounds were way too severe to staunch the bleeding completely.";
		P.injuries = fmaxf(2.5f, P.injuries - frand(0.3f, 0.7f));
	} else if (P.injuries > 1) {
		P.injuries = fmaxf(0.5f, P.injuries - frand(0.5f, 1));
		msg = P.injuries > 1 ? "You bandaged the wounds but were unable to staunch the bleeding completely."
		                     : "You managed to stop the bleeding.";
	} else {
		msg = P.injuries > 0.5f ? "You took a painkiller, easing the pain slightly." : "You took a painkiller, but it still hurts to walk.";
		P.injuries = 0.5f;
	}
	if (is(k, "firstaid2")) switch (irand(1, 6)) {
		case 1:
			g_body.superman = true;
			msg = "You have becomed overwhelmedwithadrenalineholyshitWOOOOOO~!";
			break;
		case 2:
			g_body.invertLook = !g_body.invertLook;
			msg = "You suddenly find it very difficult to turn your head.";
			break;
		case 3:
			g_body.blurTimer = 5000;
			msg = "You feel nauseated.";
			break;
		case 4:
			P.blinkEffect = 0.6f;
			P.blinkEffectTime = irand(20, 30);
			break;
		case 5:
			P.bloodloss = P.injuries = 0;
			msg = "You bandaged the wounds. The bleeding stopped completely and you feel fine.";
			break;
		default:
			msg = "You bandaged the wounds and blood started pouring heavily through the bandages.";
			P.injuries = 3.5f;
		}
	hudMessage(msg, 5);
	itemsClearSlot(slot);
}

static void timedDone(World* w, int slot)
{
	const char* k = itemsTemp(slot);
	g_use.slot = -1;
	g_items.invState[slot] = 0;
	if (isFirstAid(k)) {
		firstAidDone(slot);
	} else if (isHazmat(k)) {
		if (g_wear.hazmat) {
			wearSet(W_HAZMAT, -1, 0);
			hudMessage("You removed the hazmat suit.", 5);
			useDrop(w, slot);
			return;
		}
		wearSet(W_GASMASK, -1, 0);
		wearSet(W_NVG, -1, 0);
		wearSet(W_HAZMAT, slot, k[10] ? k[10] - '0' : 1);
		itemsPickSound(g_items.inv[slot]);
		hudMessage("You put on the hazmat suit.", 5);
	} else if (isVest(k)) {
		if (g_wear.vest) {
			wearSet(W_VEST, -1, 0);
			hudMessage("You removed the vest.", 5);
			useDrop(w, slot);
			return;
		}
		wearSet(W_VEST, slot, is(k, "vest") ? 1 : 2);
		itemsPickSound(g_items.inv[slot]);
		hudMessage(is(k, "vest") ? "You put on the vest and feel slightly encumbered."
		                         : "You put on the vest and feel heavily encumbered.", 5);
	} else if (is1499(k)) {
		itemsPickSound(g_items.inv[slot]);
		if (g_wear.mask1499) {
			wearSet(W_1499, -1, 0);
			eventsLeave1499(w, P.pos);
			return;
		}
		wearSet(W_GASMASK, -1, 0);
		wearSet(W_NVG, -1, 0);
		wearSet(W_1499, slot, is(k, "scp1499") ? 1 : 2);
		achvGive(ACHV_1499);
		P.blinkTimer = -1;
		eventsEnter1499(w, P.pos, &P.yaw);
	}
}

static const char* sfxName(const char* blitzPath)
{
	static char out[64];
	const char* p = blitzPath;
	if (!strncasecmp(p, "SFX\\", 4) || !strncasecmp(p, "SFX/", 4)) p += 4;
	int n = 0;
	for (; *p && n < 63; p++) out[n++] = *p == '\\' ? '/' : (char)tolower((unsigned char)*p);
	out[n] = 0;
	char* dot = strrchr(out, '.');
	if (dot) *dot = 0;
	return out;
}

static float drinkNumber(int d, const char* key, float fallback)
{
	const char* v = scp294Get(d, key);
	return !v[0] ? fallback : !strcasecmp(v, "true") ? 1 : (float)atof(v);
}

static void drink(int slot)
{
	int d = scp294Find(g_items.invNote[slot]);
	float strength = g_items.invState[slot] + 1;
	const char* msg = scp294Get(d, "message");
	if (msg[0]) hudMessage(msg, 6);
	bool lethal = drinkNumber(d, "lethal", 0) > 0;
	float later = drinkNumber(d, "deathtimer", 0);
	if (lethal || later > 0) bodyDeathMessage(scp294Get(d, "deathmessage"));
	g_body.deathTimer = lethal ? 1 : later * 70;
	g_body.blurTimer = drinkNumber(d, "blur", 0) * 70;
	if (g_body.vomitTimer == 0) g_body.vomitTimer = drinkNumber(d, "vomit", 0);
	g_body.shakeTimer = drinkNumber(d, "camerashake", 0);
	P.injuries = fmaxf(P.injuries + drinkNumber(d, "damage", 0), 0);
	P.bloodloss = fmaxf(P.bloodloss + drinkNumber(d, "blood loss", 0), 0);
	const char* snd = scp294Get(d, "sound");
	if (snd[0]) sfxPlay(sfxName(snd), 1.0f);
	if (drinkNumber(d, "stomachache", 0) > 0) g_body.disease[DISEASE_APPENDICITIS] = 1;
	P.blinkEffect = drinkNumber(d, "blink effect", 1) * strength;
	P.blinkEffectTime = drinkNumber(d, "blink effect timer", 1) * strength;
	g_wear.staminaEffect = drinkNumber(d, "stamina effect", 1) * strength;
	g_wear.staminaEffectTime = drinkNumber(d, "stamina effect timer", 1) * strength;
	const char* refuse = scp294Get(d, "refusemessage");
	if (refuse[0]) hudMessage(refuse, 6);
	else itemsSetSlot(slot, itemsFindTemplate("empty cup", "emptycup"), 0);
}

static void document(World* w, int slot)
{
	const ItemTemplate* t = &g_items.tpl[g_items.inv[slot]];
	const char *k = t->tempname, *n = t->name;
	float* state = &g_items.invState[slot];
	char code[8];
	if (is(n, "burnt note")) {
		snprintf(code, sizeof(code), "%d", w->accessCode);
		hudShowPage(t->doc, t->display, code, 277 / 581.0f, 469 / 819.0f, 0xFF000000);
	} else if (is(n, "document scp-372")) {
		int c = (w->accessCode * 3) % 10000;
		snprintf(code, sizeof(code), "%d", c < 1000 ? c + 1000 : c);
		hudShowPage(t->doc, t->display, code, 383 / 581.0f, 734 / 819.0f, 0xFF892D25);
	} else if (is(n, "drawing")) {
		if (*state < 1) *state = irand(1, 20);
		char page[12];
		snprintf(page, sizeof(page), "1048_%d", (int)*state);
		hudShowPage(page, t->display, NULL, 0, 0, 0);
		return;
	} else {
		hudShowPage(t->doc, t->display, NULL, 0, 0, 0);
	}
	if (*state != 0) return;
	if (is(k, "ticket")) {
		hudMessage("\"Hey, I remember this movie!\"", 10);
		nostalgia(1, 5);
	} else if (is(k, "badge")) {
		if (is(n, "old badge")) hudMessage("\"Huh? This guy looks just like me!\"", 10);
		nostalgia(6, 10);
	} else if (is(k, "oldpaper")) {
		g_body.blurTimer = 1000;
		hudMessage("\"Why does this seem so familiar?\"", 10);
		nostalgia(6, 10);
	}
	*state = 1;
}

static const char* cigarette(int slot)
{
	if (g_items.invState[slot] != 0) return "You are unable to get lit.";
	g_items.invState[slot] = 1;
	switch (irand(1, 6)) {
	case 1: return "\"I don't have anything to light it with. Umm, what about that... Nevermind.\"";
	case 2: return "You are unable to get lit.";
	case 3: itemsClearSlot(slot); return "\"I quit that a long time ago.\"";
	case 4: return "\"Even if I wanted one, I have nothing to light it with.\"";
	case 5: return "\"Could really go for one now... Wish I had a lighter.\"";
	default: itemsClearSlot(slot); return "\"Don't plan on starting, even at a time like this.\"";
	}
}

static void strangeBottle(World* w, int slot)
{
	const char* msg;
	switch (irand(1, 5)) {
	case 1:
		P.injuries = 3.5f;
		msg = "You started bleeding heavily.";
		break;
	case 2:
		P.injuries = P.bloodloss = 0;
		msg = "Your wounds are healing up rapidly.";
		break;
	case 3:
		P.injuries = fmaxf(0, P.injuries - frand(0.5f, 3.5f));
		P.bloodloss = fmaxf(0, P.bloodloss - frand(10, 100));
		msg = "You feel much better.";
		break;
	case 4:
		g_body.blurTimer = 10000;
		P.bloodloss = 0;
		msg = "You feel nauseated.";
		break;
	default: {
		const char* room = worldRoomAt(w, P.pos);
		P.blinkTimer = -10;
		if (is(room, "dimension1499") || is(room, "gatea") || is(room, "exit1")) {
			P.injuries = 2.5f;
			msg = "You started bleeding heavily.";
		} else {
			g_use.enterPocket = true;
			msg = "For some inexplicable reason, you find yourself inside the pocket dimension.";
		}
	}
	}
	itemsClearSlot(slot);
	hudMessage(msg, 8);
}

static void syringe(const char* k, int slot)
{
	const char* msg;
	if (is(k, "syringe")) {
		g_wear.healTimer = 30;
		g_wear.staminaEffect = 0.5f;
		g_wear.staminaEffectTime = 20;
		msg = "You injected yourself with the syringe and feel a slight adrenaline rush.";
	} else if (is(k, "finesyringe")) {
		g_wear.healTimer = frand(20, 40);
		g_wear.staminaEffect = frand(0.5f, 0.8f);
		g_wear.staminaEffectTime = frand(20, 30);
		msg = "You injected yourself with the syringe and feel an adrenaline rush.";
	} else switch (irand(1, 3)) {
		case 1:
			g_wear.healTimer = frand(40, 60);
			g_wear.staminaEffect = 0.1f;
			g_wear.staminaEffectTime = 30;
			msg = "You injected yourself with the syringe and feel a huge adrenaline rush.";
			break;
		case 2:
			g_body.superman = true;
			msg = "You injected yourself with the syringe and feel a humongous adrenaline rush.";
			break;
		default:
			g_body.vomitTimer = 30;
			msg = "You injected yourself with the syringe and feel a pain in your stomach.";
		}
	itemsClearSlot(slot);
	hudMessage(msg, 8);
}

static void eyedrops(const char* k, int slot)
{
	bool super = is(k, "supereyedrops"), fine = is(k, "fineeyedrops");
	if (!g_wear.ring714) {
		P.blinkEffect = super ? 0 : fine ? 0.4f : 0.6f;
		P.blinkEffectTime = super ? 60 : fine ? irand(30, 40) : irand(20, 30);
		if (super) g_body.eyeStuck = 10000;
		else g_body.blurTimer = 200;
		if (fine) P.bloodloss = fmaxf(P.bloodloss - 1, 0);
	}
	if (super) g_body.blurTimer = 1000;
	itemsClearSlot(slot);
}

void useSlot(World* w, int slot)
{
	if (slot < 0 || slot >= INV_SLOTS || g_items.inv[slot] < 0) return;
	const ItemTemplate* t = &g_items.tpl[g_items.inv[slot]];
	const char* k = t->tempname;
	if (g_use.slot == slot) {
		useCancel();
		return;
	}
	if (g_wear.hazmat && !isHazmat(k)) {
		hudMessage("You cannot use any items while wearing a hazmat suit.", 5);
		return;
	}
	if (is(k, "nvgoggles")) goggles(slot, NVG_GREEN);
	else if (is(k, "supernv")) goggles(slot, NVG_SUPER);
	else if (is(k, "finenvgoggles")) goggles(slot, NVG_FINE);
	else if (is(k, "gasmask")) gasMask(slot, 1);
	else if (is(k, "supergasmask")) gasMask(slot, 2);
	else if (is(k, "gasmask3")) gasMask(slot, 3);
	else if (is(k, "scp714")) {
		if (!g_wear.ring714) achvGive(ACHV_714);
		hudMessage(g_wear.ring714 ? "You removed the ring." : "You put on the ring.", 5);
		wearSet(W_714, slot, !g_wear.ring714);
	} else if (is(k, "scp427")) {
		if (!g_wear.locket427) achvGive(ACHV_427);
		hudMessage(g_wear.locket427 ? "You closed the locket." : "You opened the locket.", 5);
		wearSet(W_427, slot, !g_wear.locket427);
	} else if (is1499(k) && g_wear.hazmat) {
		hudMessage("You are not able to wear SCP-1499 and a hazmat suit at the same time.", 5);
	} else if (isHazmat(k) || isVest(k) || is1499(k)) {
		g_items.invState[slot] = 0;
		g_use.slot = slot;
	} else if (isFirstAid(k)) {
		if (P.injuries == 0 && P.bloodloss == 0) {
			hudMessage("You do not need to use a first aid kit right now.", 5);
		} else if (bodyCanUse(false, true, true)) {
			g_items.invState[slot] = 0;
			P.crouch = true;
			g_use.slot = slot;
		}
	} else if (is(k, "1123")) {
		touch1123(w);
	} else if (!strncmp(k, "key", 3) && k[3]) {
		hudMessage("Hold it and press a door's button to use it.", 4);
	} else if (is(k, "scp860") || is(k, "hand") || is(k, "hand2") || is(k, "25ct")) {
		hudMessage("Hold it and use it on something that fits.", 4);
	} else if (is(k, "scp513")) {
		sfxPlay("scp/513/bell1", 1.0f);
		npcsSpawn5131(P.pos);
	} else if (is(k, "scp500")) {
		if (!bodyCanUse(false, false, true)) return;
		achvGive(ACHV_500);
		hudMessage(g_wear.infect > 0 ? "You swallowed the pill. Your nausea is fading." : "You swallowed the pill.", 7);
		g_body.deathTimer = 0;
		g_wear.infect = 0;
		P.stamina = 100;
		memset(g_body.disease, 0, sizeof(g_body.disease));
		if (g_wear.staminaEffect > 1) g_wear.staminaEffect = 1;
		itemsClearSlot(slot);
	} else if (is(k, "scp500death") || is(k, "pill")) {
		if (!bodyCanUse(false, false, true)) return;
		if (is(k, "scp500death")) g_wear.timer427 = fmaxf(g_wear.timer427, 70 * 360);
		hudMessage("You swallowed the pill.", 7);
		itemsClearSlot(slot);
	} else if (is(k, "veryfinefirstaid")) {
		if (bodyCanUse(false, false, true)) strangeBottle(w, slot);
	} else if (strstr(k, "eyedrops")) {
		if (bodyCanUse(false, false, false)) eyedrops(k, slot);
	} else if (strstr(k, "syringe")) {
		if (bodyCanUse(false, true, true)) syringe(k, slot);
	} else if (is(k, "paper") || is(k, "ticket") || is(k, "badge") || is(k, "oldpaper")) {
		document(w, slot);
	} else if (is(k, "scp1025")) {
		achvGive(ACHV_1025);
		int page = irand(0, 5);
		char key[12];
		snprintf(key, sizeof(key), "1025_%d", page);
		hudShowPage(key, t->display, NULL, 0, 0, 0);
		if (!g_wear.ring714) g_body.disease[page] = fmaxf(1, g_body.disease[page]);
	} else if (is(k, "cup")) {
		if (bodyCanUse(false, false, true)) drink(slot);
	} else if (isRadio(k)) {
		g_items.selected = slot;
		g_hud.tab = TAB_RADIO;
	} else if (is(k, "nav") || is(k, "navigator")) {
		g_items.selected = slot;
		g_hud.tab = TAB_MAP;
	} else if (is(k, "clipboard") || is(k, "wallet")) {
		g_hud.box = g_items.invBox[slot];
		g_hud.boxSlot = slot;
		g_hud.tab = TAB_BOX;
	} else if (is(k, "cigarette")) {
		if (bodyCanUse(false, false, true)) hudMessage(cigarette(slot), 5);
	} else if (is(k, "420") || is(k, "420s")) {
		if (!bodyCanUse(false, false, true)) return;
		if (g_wear.ring714) {
			hudMessage("\"DUDE WTF THIS SHIT DOESN'T EVEN WORK\"", 5);
		} else if (is(k, "420")) {
			hudMessage("\"MAN DATS SUM GOOD ASS SHIT\"", 5);
			P.injuries = fmaxf(P.injuries - 0.5f, 0);
			g_body.blurTimer = 500;
			achvGive(ACHV_420);
			sfxPlay("music/420j", 1.0f);
		} else {
			hudMessage("\"UH WHERE... WHAT WAS I DOING AGAIN... MAN I NEED TO TAKE A NAP...\"", 6);
			die("Subject D-9341 found in a comatose state in [DATA REDACTED]. The subject was holding what appears to be a "
			    "cigarette while smiling widely. Chemical analysis of the cigarette has been inconclusive, although it seems to "
			    "contain a high concentration of an unidentified chemical whose molecular structure is remarkably similar to that "
			    "of tetrahydrocannabinol.");
		}
		itemsClearSlot(slot);
	} else if (is(k, "key")) {
		if (g_items.invState[slot] == 0) {
			nostalgia(6, 10);
			hudMessage("\"Isn't this the key to that old shack? The one where I... No, it can't be.\"", 10);
		}
		g_items.invState[slot] = 1;
	} else if (is(k, "coin")) {
		if (g_items.invState[slot] == 0) nostalgia(1, 5);
		g_items.invState[slot] = 1;
	} else if (is(k, "bat") || is(k, "18vbat")) {
		hudMessage("Drag the battery onto the device it belongs in.", 4);
	}
}

static bool boxable(const char* container, int slot)
{
	const char *k = itemsTemp(slot), *n = itemsName(slot);
	bool card = is(n, "playing card") || is(n, "mastercard");
	static const char* ok[] = { "paper", "key1", "key2", "key3", "key4", "key5", "key6", "misc", "oldpaper", "badge", "ticket",
	                            "25ct", "coin", "key", "scp860" };
	bool listed = false;
	for (size_t i = 0; i < sizeof(ok) / sizeof(ok[0]); i++) listed |= is(k, ok[i]);
	if (!listed) return false;
	if (card) return true;
	if (is(container, "clipboard")) return !is(k, "misc") && !is(k, "25ct") && !is(k, "coin") && !is(k, "key") && !is(k, "scp860");
	return !is(k, "misc") && !is(k, "paper") && !is(k, "oldpaper");
}

static const char* putIn(int from, int to)
{
	static char msg[96];
	const char* container = itemsTemp(to);
	bool clip = is(container, "clipboard");
	if (!boxable(container, from)) return "You cannot combine these two items.";
	BoxedItem* box = g_items.box[g_items.invBox[to]];
	for (int k = 0; k < BOX_SLOTS && g_items.invBox[to]; k++) {
		if (box[k].tpl >= 0) continue;
		const ItemTemplate* t = &g_items.tpl[g_items.inv[from]];
		box[k] = (BoxedItem){ g_items.inv[from], g_items.invState[from] };
		itemsPickSound(g_items.inv[from]);
		if (!clip) snprintf(msg, sizeof(msg), "You put %s into the wallet.", t->display);
		else if (is(t->tempname, "paper") || is(t->tempname, "oldpaper")) snprintf(msg, sizeof(msg), "This document was added to the clipboard.");
		else snprintf(msg, sizeof(msg), "%s%s was added to the clipboard.", is(t->tempname, "badge") ? "" : "The ", t->display);
		itemsClearSlot(from);
		return msg;
	}
	return clip ? "The paperclip is not strong enough to hold any more items." : "The wallet is full.";
}

static const char* battery(int from, int to, bool big)
{
	const char *n = itemsName(to), *k = itemsTemp(to);
	float full = 100;
	const char* msg;
	if (!strncmp(n, "s-nav", 5)) {
		if (is(n, "s-nav navigator ultimate")) return "There seems to be no place for batteries in this navigator.";
		if (big) return "The battery does not fit inside this navigator.";
		msg = "You replaced the navigator's battery.";
	} else if (isRadio(k)) {
		if (is(k, "fineradio") || is(k, "veryfineradio")) return "There seems to be no place for batteries in this radio.";
		if (is(k, "18vradio") != big) return "The battery does not fit inside this radio.";
		msg = "You replaced the radio's battery.";
	} else if (is(n, "night vision goggles") && !big) {
		if (is(k, "finenvgoggles")) return "There seems to be no place for batteries in these night vision goggles.";
		full = 1000;
		g_use.nvgDead = false;
		msg = "You replaced the goggles' battery.";
	} else {
		return "You cannot combine these two items.";
	}
	itemsPickSound(g_items.inv[from]);
	itemsClearSlot(from);
	g_items.invState[to] = full;
	return msg;
}

void useMove(int from, int to)
{
	if (from == to || from < 0 || to < 0 || g_items.inv[from] < 0) return;
	useCancel();
	if (g_items.inv[to] < 0) {
		g_items.inv[to] = g_items.inv[from];
		memcpy(g_items.invNote[to], g_items.invNote[from], sizeof(g_items.invNote[to]));
		g_items.invState[to] = g_items.invState[from];
		g_items.invBox[to] = g_items.invBox[from];
		wearMoveSlot(from, to);
		bool held = g_items.selected == from;
		itemsClearSlot(from);
		if (held) g_items.selected = to;
		return;
	}
	const char *k = itemsTemp(from), *other = itemsTemp(to), *msg = "You cannot combine these two items.";
	if (is(other, "clipboard") || is(other, "wallet")) msg = putIn(from, to);
	else if (is(k, "bat") || is(k, "18vbat")) msg = battery(from, to, is(k, "18vbat"));
	hudMessage(msg, 5);
}

void useTakeOut(int b, int k)
{
	BoxedItem* it = &g_items.box[b][k];
	if (b <= 0 || it->tpl < 0) return;
	int slot = itemsFreeSlot();
	if (slot < 0) {
		hudMessage("You cannot carry any more items.", 5);
		return;
	}
	itemsSetSlot(slot, it->tpl, it->state);
	itemsPickSound(it->tpl);
	it->tpl = -1;
}

bool useTakePocketDimension(void)
{
	bool r = g_use.enterPocket;
	g_use.enterPocket = false;
	return r;
}

static void loopOn(int i, const char* snd, float vol)
{
	if (!sfxPlaying(g_use.chan[i])) g_use.chan[i] = sfxPlay(snd, vol);
}

static void radioOff(void)
{
	for (int i = 0; i < 7; i++) {
		if (g_use.chan[i] >= 0) sfxStop(g_use.chan[i]);
		g_use.chan[i] = -1;
	}
}

void useRadioChannel(int channel)
{
	channel = (channel + 5) % 5;
	if (channel == g_use.channel) return;
	radioOff();
	sfxPlay("radio/squelch", 1.0f);
	g_use.channel = channel;
}

static void codeChannel(const World* w, float dt)
{
	loopOn(0, "radio/static", 0.5f);
	char code[8];
	snprintf(code, sizeof(code), "%d", w->accessCode);
	float before = g_use.codeTimer;
	g_use.codeTimer += FRAMES(dt);
	float mark = g_use.codeBeep * 50.0f;
	if (before <= mark && g_use.codeTimer > mark) {
		sfxPlay("radio/buzz", 1.0f);
		if (++g_use.codeBeep >= code[g_use.codeDigit] - '0') {
			g_use.codeBeep = 0;
			g_use.codeTimer = -100;
			if (++g_use.codeDigit == 4) {
				g_use.codeDigit = 0;
				g_use.codeTimer = -200;
			}
		}
	}
	int n = irand(5, 30);
	for (int i = 0; i < n; i++) g_use.radioText[i] = (char)irand(33, 100);
	g_use.radioText[n] = 0;
}

static void emergencyChannel(void)
{
	loopOn(3, "radio/static", 0.5f);
	if (!npcsMtfCalled() || rand() % 12) return;
	int t = ++g_use.radio[3];
	if (t == 40 || (t >= 400 && t <= 2400 && t % 400 == 0)) {
		int i = t / 400;
		if (g_use.heardMtf[i]) return;
		g_use.heardMtf[i] = true;
		char snd[32];
		snprintf(snd, sizeof(snd), "character/mtf/random%d", i + 1);
		sfxStop(g_use.chan[3]);
		g_use.chan[3] = sfxPlay(snd, 1.0f);
	}
}

static void chatterChannel(void)
{
	loopOn(6, "radio/static", 0.35f);
	if (sfxPlaying(g_use.chan[4])) return;
	if (!eventsRemoteDoorOn() && !g_use.radio[8]) {
		g_use.radio[8] = 1;
		g_use.chan[4] = sfxPlay("radio/chatter3", 1.0f);
		return;
	}
	if (rand() % 12) return;
	static const struct {
		int at;
		const char* snd;
	} lines[10] = { { 10, "radio/ohgod" }, { 100, "radio/chatter2" }, { 158, "radio/franklin1" }, { 200, "radio/chatter4" },
		            { 260, "scp/035/radiohelp1" }, { 300, "radio/chatter1" }, { 350, "radio/franklin2" },
		            { 400, "scp/035/radiohelp2" }, { 450, "radio/franklin3" }, { 600, "radio/franklin4" } };
	int t = ++g_use.radio[4];
	for (int i = 0; i < 10; i++) {
		if (lines[i].at != t || g_use.heardChatter[i]) continue;
		if ((i == 0 && eventsContained106()) || (i == 2 && npcsMtfCalled())) continue;
		g_use.heardChatter[i] = true;
		g_use.chan[4] = sfxPlay(lines[i].snd, 1.0f);
	}
}

void useRadioVoice(const char* name)
{
	int slot = g_items.selected;
	const char* k = itemsTemp(slot);
	if (g_hud.tab != TAB_RADIO || !isRadio(k) || is(k, "veryfineradio") || g_use.channel != 3 || g_items.invState[slot] <= 0) return;
	sfxStop(g_use.chan[3]);
	g_use.chan[3] = sfxPlay(name, 1.0f);
}

static void radio(const World* w, float dt)
{
	int slot = g_items.selected;
	const char* k = itemsTemp(slot);
	if (g_hud.tab != TAB_RADIO || !isRadio(k)) {
		if (g_hud.tab == TAB_RADIO) g_hud.tab = TAB_ITEMS;
		radioOff();
		return;
	}
	float* state = &g_items.invState[slot];
	if (*state <= 100) *state = fmaxf(0, *state - FRAMES(dt) * 0.004f);
	g_use.radioText[0] = 0;
	if (*state <= 0) {
		radioOff();
		return;
	}
	if (is(k, "veryfineradio")) {
		codeChannel(w, dt);
		return;
	}
	if (pdActive() || eventsCoffinDistance() < 4) {
		loopOn(5, "radio/static", 1.0f);
		return;
	}
	switch (g_use.channel) {
	case 0:
		loopOn(0, "radio/static", 0.5f);
		snprintf(g_use.radioText, sizeof(g_use.radioText), "        USER TRACK PLAYER - NOT ENABLED     ");
		break;
	case 1:
		snprintf(g_use.radioText, sizeof(g_use.radioText), "        WARNING - CONTAINMENT BREACH          ");
		if (!sfxPlaying(g_use.chan[1])) {
			bool second = g_use.radio[1] >= 5;
			g_use.radio[1] = second ? 0 : g_use.radio[1] + 1;
			g_use.chan[1] = sfxPlay(second ? "radio/radioalarm2" : "radio/radioalarm", 1.0f);
		}
		break;
	case 2:
		snprintf(g_use.radioText, sizeof(g_use.radioText), "        SCP Foundation On-Site Radio          ");
		if (!sfxPlaying(g_use.chan[2])) {
			if (++g_use.radio[2] == 17) g_use.radio[2] = 1;
			char snd[24];
			snprintf(snd, sizeof(snd), "radio/scpradio%d", g_use.radio[2] % 2 ? 0 : g_use.radio[2] / 2);
			g_use.chan[2] = sfxPlay(snd, 1.0f);
		}
		break;
	case 3:
		snprintf(g_use.radioText, sizeof(g_use.radioText),
		         "             EMERGENCY CHANNEL - RESERVED FOR COMMUNICATION IN THE EVENT OF A CONTAINMENT BREACH         ");
		emergencyChannel();
		break;
	default: chatterChannel(); break;
	}
}

int useBattery(const char* tempname)
{
	for (int s = 0; s < INV_SLOTS; s++)
		if (is(itemsTemp(s), tempname)) return (int)g_items.invState[s];
	return 0;
}

static void nightVision(float dt)
{
	if (g_wear.nvg != NVG_GREEN && g_wear.nvg != NVG_SUPER) {
		g_use.nvgDead = false;
		return;
	}
	int slot = g_wear.slot[W_NVG];
	if (slot < 0) return;
	float* state = &g_items.invState[slot];
	*state = fmaxf(*state - FRAMES(dt) * 0.02f * g_wear.nvg, 0);
	g_use.nvgDead = *state <= 0;
	if (g_use.nvgDead) {
		hudMessage("The batteries in these night vision goggles died.", 5);
		P.blinkTimer = -1;
	}
	if (g_wear.nvg == NVG_SUPER) {
		g_use.nvgRefresh -= FRAMES(dt);
		if (g_use.nvgRefresh <= -10) g_use.nvgRefresh = 600;
	}
}

void useUpdate(World* w, float dt)
{
	if (g_use.slot >= 0) {
		float rate = useRate(itemsTemp(g_use.slot));
		if (rate == 0) {
			g_use.slot = -1;
		} else {
			float* state = &g_items.invState[g_use.slot];
			*state = fminf(*state + FRAMES(dt) * rate, 100);
			if (*state >= 100) timedDone(w, g_use.slot);
		}
	}
	int held = g_items.selected;
	if (g_hud.tab == TAB_MAP) {
		if (strcmp(itemsTemp(held), "nav")) g_hud.tab = TAB_ITEMS;
		else if (g_items.invState[held] <= 100) g_items.invState[held] = fmaxf(0, g_items.invState[held] - FRAMES(dt) * 0.005f);
	}
	if (g_hud.tab == TAB_BOX && (g_items.inv[g_hud.boxSlot] < 0 || g_items.invBox[g_hud.boxSlot] != g_hud.box)) g_hud.tab = TAB_ITEMS;
	radio(w, dt);
	nightVision(dt);
}
