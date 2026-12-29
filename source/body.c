#include "body.h"

#include <3ds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "console.h"
#include "difficulty.h"
#include "events.h"
#include "fx.h"
#include "hud.h"
#include "npc.h"
#include "pd.h"
#include "player.h"
#include "wear.h"

#define P g_player
#define DEG2RAD ((float)M_PI / 180.0f)
#define FRAMES(dt) ((dt) * 70.0f)

Body g_body;

static float frand(float lo, float hi) { return lo + (hi - lo) * (rand() / (float)RAND_MAX); }
static bool passed(float before, float now, float mark) { return before < mark && now >= mark; }
static bool chance(float perFrame, float dt) { return frand(0, 1) < perFrame * FRAMES(dt); }
static float toward(float target, float now, float smooth, float dt) { return now + (target - now) * fminf(1.0f, FRAMES(dt) / smooth); }
static float seconds(void) { return (float)(osGetTime() % 3600000) / 1000.0f; }

void bodyReset(void)
{
	memset(&g_body, 0, sizeof(g_body));
	g_body.heartRate = 70;
	g_body.lights = 1;
	g_body.breathChan = g_body.coughChan = g_body.vomitChan = g_body.locketChan[0] = g_body.locketChan[1] = -1;
	g_body.blurTimer = 100;
}

void bodyDeathMessage(const char* msg) { snprintf(g_body.deathMessage, sizeof(g_body.deathMessage), "%s", msg); }

static bool masked(void) { return g_wear.gasMask || g_wear.mask1499; }

static void breathe(int kind, float volume)
{
	if (sfxPlaying(g_body.breathChan)) return;
	char snd[40];
	snprintf(snd, sizeof(snd), "character/d9341/breath%d%s", kind, masked() ? "gas" : "");
	g_body.breathChan = sfxPlay(snd, volume);
}

void bodyCough(void)
{
	if (sfxPlaying(g_body.coughChan)) return;
	char snd[32];
	snprintf(snd, sizeof(snd), "character/d9341/cough%d", 1 + rand() % 3);
	g_body.coughChan = sfxPlay(snd, 1.0f);
}

void bodyDamageSound(int first, int last)
{
	char snd[32];
	snprintf(snd, sizeof(snd), "character/d9341/damage%d", first + rand() % (last - first + 1));
	sfxPlay(snd, 1.0f);
}

bool bodyCanUse(bool withHazmat, bool withGasMask, bool withEyewear)
{
	if (!withHazmat && g_wear.hazmat) {
		hudMessage("You can't use that item while wearing a hazmat suit.", 5);
		return false;
	}
	if (!withGasMask && masked()) {
		hudMessage("You can't use that item while wearing a gas mask.", 5);
		return false;
	}
	if (!withEyewear && g_wear.nvg) hudMessage("You can't use that item while wearing headgear.", 5);
	return true;
}

static bool locketHolds(void) { return g_wear.locket427 && g_wear.timer427 < 70 * 360; }

static const char* diseases(float dt)
{
	float f = FRAMES(dt), *d = g_body.disease;
	if (d[DISEASE_COLD] > 0) {
		if (chance(1 / 1000.0f, dt)) bodyCough();
		P.stamina -= f * 0.3f;
	}
	if (d[DISEASE_POX] > 0 && chance(1 / 9000.0f, dt) && g_hud.messageTime <= 0) hudMessage("Your skin is feeling itchy.", 4);
	if (d[DISEASE_LUNGS] > 0) {
		if (chance(1 / 800.0f, dt)) bodyCough();
		P.stamina -= f * 0.1f;
	}
	if (d[DISEASE_APPENDICITIS] > 0) {
		float before = d[DISEASE_APPENDICITIS];
		if (!locketHolds()) d[DISEASE_APPENDICITIS] += f * 0.0005f;
		if (passed(before, d[DISEASE_APPENDICITIS], 20)) hudMessage("The pain in your stomach is becoming unbearable.", 5);
		else if (passed(before, d[DISEASE_APPENDICITIS], 10)) hudMessage("Your stomach is aching.", 5);
		if (d[DISEASE_APPENDICITIS] > 20) P.stamina -= f * 0.3f;
	}
	if (d[DISEASE_ASTHMA] > 0 && P.stamina < 35) {
		if (chance(1.0f / (140 + fmaxf(P.stamina, 0) * 8), dt)) bodyCough();
		P.speed = toward(0, P.speed, 10 + fmaxf(P.stamina, 0) * 15, dt);
	}
	if (d[DISEASE_CARDIAC] > 0) {
		if (!locketHolds()) d[DISEASE_CARDIAC] += f * 0.35f / 70 * 70;
		if (d[DISEASE_CARDIAC] > 110) {
			g_body.heartRate = 0;
			g_body.heartVolume = 0;
			g_body.blurTimer = fmaxf(g_body.blurTimer, 500);
			if (d[DISEASE_CARDIAC] > 140)
				return "\"He died of a cardiac arrest after reading SCP-1025, that's for sure. Is there such a thing as psychosomatic "
				       "cardiac arrest, or does SCP-1025 have some anomalous properties we are not yet aware of?\"";
		} else {
			g_body.heartRate = fmaxf(g_body.heartRate, 70 + d[DISEASE_CARDIAC]);
			g_body.heartVolume = 1;
		}
	}
	return NULL;
}

static void drip(World* w, int decal, float size)
{
	float at[3] = { P.pos[0] + frand(-0.05f, 0.05f), P.pos[1], P.pos[2] + frand(-0.05f, 0.05f) };
	fxFloorDecal(w, decal, at, size);
	char snd[36];
	snprintf(snd, sizeof(snd), "character/d9341/blooddrip%d", rand() % 3);
	sfxPlay(snd, frand(0, 0.8f));
}

static const char* locket(World* w, float dt)
{
	float before = g_wear.timer427;
	if (before < 70 * 360) {
		if (!g_wear.locket427) {
			sfxStop(g_body.locketChan[0]);
			sfxStop(g_body.locketChan[1]);
			g_body.locketChan[0] = g_body.locketChan[1] = -1;
			return NULL;
		}
		float f = FRAMES(dt);
		g_wear.timer427 += f;
		P.injuries = fmaxf(P.injuries - 0.0005f * f, 0);
		if (P.injuries <= 1) P.bloodloss = fmaxf(P.bloodloss - 0.001f * f, 0);
		g_wear.infect = fmaxf(g_wear.infect - 0.001f * f, 0);
		for (int i = 0; i < DISEASES; i++) g_body.disease[i] = fmaxf(g_body.disease[i] - 0.001f * f, 0);
		if (!sfxPlaying(g_body.locketChan[0])) g_body.locketChan[0] = sfxPlay("scp/427/effect", 1.0f);
		if (g_wear.timer427 >= 70 * 180 && !sfxPlaying(g_body.locketChan[1])) g_body.locketChan[1] = sfxPlay("scp/427/transform", 1.0f);
		if (passed(before, g_wear.timer427, 70 * 60)) hudMessage("You feel refreshed and energetic.", 5);
		else if (passed(before, g_wear.timer427, 70 * 180)) hudMessage("You feel gentle muscle spasms all over your body.", 5);
		else if (passed(before, g_wear.timer427, 70 * 360)) hudMessage("Your muscles are swelling. You feel more powerful than ever.", 5);
		return NULL;
	}
	if (before == 70 * 360) hudMessage("Your muscles are swelling. You feel more powerful than ever.", 5);
	g_wear.timer427 += FRAMES(dt);
	if (passed(before, g_wear.timer427, 70 * 390)) hudMessage("You can't feel your legs. But you don't need legs anymore.", 5);
	if (!sfxPlaying(g_body.locketChan[0])) g_body.locketChan[0] = sfxPlay("scp/427/effect", 1.0f);
	if (!sfxPlaying(g_body.locketChan[1])) g_body.locketChan[1] = sfxPlay("scp/427/transform", 1.0f);
	if (chance(0.01f, dt)) {
		drip(w, DECAL_427, frand(0.03f, 0.08f) * 2);
		g_body.blurTimer = 800;
	}
	if (g_wear.timer427 >= 70 * 420) return "\"Requesting support from MTF Nu-7. We need more firepower to take this thing down.\"";
	if (g_wear.timer427 >= 70 * 390) P.crouch = true;
	return NULL;
}

static const char* infectDeath(const World* w)
{
	const char* room = worldRoomAt(w, P.pos);
	if (!strcmp(room, "dimension1499"))
		return "The whereabouts of SCP-1499 are still unknown, but a recon team has been dispatched to investigate reports of a violent "
		       "attack to a church in the Russian town of [REDACTED].";
	if (!strcmp(room, "gatea"))
		return "Subject D-9341 found wandering around Gate A. Subject was immediately terminated by Nine-Tailed Fox and sent for autopsy. "
		       "SCP-008 infection was confirmed, after which the body was incinerated.";
	if (!strcmp(room, "exit1"))
		return "Subject D-9341 found wandering around Gate B. Subject was immediately terminated by Nine-Tailed Fox and sent for autopsy. "
		       "SCP-008 infection was confirmed, after which the body was incinerated.";
	return "";
}

static const char* infection(World* w, float dt)
{
	if (g_wear.infect <= 0) return NULL;
	const char* room = worldRoomAt(w, P.pos);
	bool scene = !(worldInTunnels(w, P.pos) && !strcmp(room, "room860")) && strcmp(room, "dimension1499") && !pdActive() &&
	             strcmp(room, "gatea") && !(!strcmp(room, "exit1") && P.pos[1] > 1040 * 8.0f / 2048);
	float before = g_wear.infect, f = FRAMES(dt);
	if (before < 93) {
		if (!locketHolds() && g_wear.timer427 < 70 * 360) g_wear.infect = fminf(before + f * 0.002f, 100);
		float now = g_wear.infect;
		g_body.blurTimer = fmaxf(now * 3 * (2 - P.crouchState), g_body.blurTimer);
		g_body.heartRate = fmaxf(g_body.heartRate, 100);
		g_body.heartVolume = fmaxf(g_body.heartVolume, now / 120);
		for (int i = 0; i <= 6; i++)
			if (now > i * 15 + 10 && before <= i * 15 + 10) {
				char snd[24];
				snprintf(snd, sizeof(snd), "scp/008/voices%d", i);
				sfxPlay(snd, 1.0f);
			}
		if (now > 20 && before <= 20) hudMessage("You feel kinda feverish.", 6);
		else if (now > 40 && before <= 40) hudMessage("You feel nauseated.", 6);
		else if (now > 60 && before <= 60) hudMessage("The nausea's getting worse.", 6);
		else if (now > 80 && before <= 80) hudMessage("You feel very faint.", 6);
		else if (now >= 91.5f) {
			P.blinkTimer = fmaxf(fminf(-10 * (now - 91.5f), P.blinkTimer), -10);
			g_body.zombie = g_body.unableToMove = true;
			if (now >= 92.7f && before < 92.7f && scene) {
				float pos[3], yaw;
				if (eventsInfectScene(w, pos, &yaw)) {
					memcpy(P.pos, pos, sizeof(pos));
					P.yaw = yaw;
					worldStream(w, P.pos);
					g_body.unableToMove = false;
				}
			}
		}
		return NULL;
	}
	g_wear.infect = fminf(before + f * 0.004f, 100);
	float now = g_wear.infect, target[3];
	if (!scene || !eventsInfectTarget(target)) {
		P.blinkTimer = fmaxf(fminf(-10 * (now - 96), P.blinkTimer), -10);
		return infectDeath(w);
	}
	P.yaw = atan2f(target[0] - P.pos[0], -(target[2] - P.pos[2])) / DEG2RAD;
	if (now < 94.7f) {
		g_body.blurTimer = 900;
		if (now > 94.5f) P.blinkTimer = fmaxf(fminf(-50 * (now - 94.5f), P.blinkTimer), -10);
		P.pitch = toward(-10, P.pitch, 20, dt);
		g_body.forceMove = 0.75f;
		g_body.forceAngle = 0;
		P.injuries = 2.5f;
		P.bloodloss = 0;
		g_body.unableToMove = false;
		return NULL;
	}
	g_body.unableToMove = true;
	sfxPlay("scp/008/killscientist2", 1.0f);
	eventsInfectKill(w);
	return "Subject D-9341 found ingesting Dr. [REDACTED] at Sector [REDACTED]. Subject was immediately terminated by Nine-Tailed Fox "
	       "and sent for autopsy. SCP-008 infection was confirmed, after which the body was incinerated.";
}

static void vomiting(World* w, float dt)
{
	float ms = seconds() * 1000;
	if (g_body.shakeTimer > 0) {
		g_body.shakeTimer -= dt;
		g_body.shake = 2;
	}
	if (g_body.vomitTimer > 0) {
		g_body.vomitTimer -= dt;
		if (fmodf(ms, 1600) < frand(200, 400)) {
			if (g_body.blurTimer == 0) g_body.blurTimer = frand(10, 20) * 70;
			g_body.shake = frand(0, 2);
		}
		if (rand() % 50 == 0 && fmodf(ms, 4000) < 200) bodyCough();
		if (g_body.vomitTimer < 10 && frand(0, 500 * fmaxf(g_body.vomitTimer, 0)) < 2 && !sfxPlaying(g_body.vomitChan) && g_body.retch <= 0) {
			g_body.vomitChan = sfxPlay(rand() % 2 ? "scp/294/retch1" : "scp/294/retch2", 1.0f);
			g_body.retch = 0.3f;
		}
		if (g_body.retch > 0) {
			g_body.retch -= dt;
			P.pitch = fmaxf(P.pitch - dt * 120, -70);
		}
		if (g_body.vomitTimer <= 0) g_body.vomitTimer = -0.001f;
	} else if (g_body.vomitTimer < 0) {
		g_body.vomitTimer -= dt;
		g_body.noControl = g_body.vomitTimer > -5;
		if (g_body.noControl && fmodf(ms, 400) < 50) g_body.shake = 4;
		if (!g_body.vomiting) {
			g_body.vomiting = true;
			g_body.blurTimer = 40 * 70;
			g_body.vomitChan = sfxPlay("scp/294/vomit", 1.0f);
			g_body.savedInjuries = P.injuries;
			g_body.savedBloodloss = P.bloodloss;
			P.injuries = 1.5f;
			P.bloodloss = 70;
			g_body.eyeIrritation = 9 * 70;
			Decal* d = fxFloorDecal(w, 5, P.pos, 0.001f);
			if (d) {
				d->sizeChange = 0.001f;
				d->maxSize = 0.6f;
				d->rgb[0] = d->rgb[2] = 0;
				d->rgb[1] = 150;
			}
		}
		P.pitch = fmaxf(P.pitch - fmaxf(1 + g_body.vomitTimer / 10, 0) * dt * 90, -70);
		if (g_body.vomitTimer < -15) {
			g_body.vomitTimer = 0;
			g_body.vomiting = false;
			breathe(0, 1.0f);
			P.injuries = g_body.savedInjuries;
			P.bloodloss = g_body.savedBloodloss;
		}
	}
}

static const char* smoke(float dt)
{
	if (g_body.inSmoke) {
		g_body.eyeIrritation += FRAMES(dt) * 4;
		if (g_body.eyeIrritation > 70 * 6) g_body.blur = fmaxf(g_body.blur, (g_body.eyeIrritation - 70 * 6) / (70.0f * 24));
		if (chance(1 / 150.0f, dt)) bodyCough();
		if (g_body.eyeIrritation > 70 * 24)
			return "Subject D-9341 found dead in [DATA REDACTED]. Cause of death: Suffocation due to decontamination gas.";
	}
	if (g_body.eyeIrritation > 0) {
		P.blinkTimer -= fminf(g_body.eyeIrritation / 100 + 1, 4) * FRAMES(dt) * (P.blinkTimer > 0);
		g_body.eyeIrritation = fmaxf(0, g_body.eyeIrritation - FRAMES(dt));
	}
	return NULL;
}

static void mind(float dt)
{
	float f = FRAMES(dt);
	if (g_wear.ring714) g_body.sanity = fmaxf(-850, g_body.sanity);
	if (g_body.sanity < 0) {
		if (!g_body.keepSanity) g_body.sanity = fminf(g_body.sanity + f, 0);
		if (g_body.sanity < -200) {
			g_body.heartVolume = fminf(fabsf(g_body.sanity + 200) / 500, 1);
			g_body.heartRate = fmaxf(70 + fabsf(g_body.sanity + 200) / 6, g_body.heartRate);
		}
	}
	g_body.keepSanity = false;
	if (g_body.eyeStuck > 0) {
		float before = g_body.eyeStuck;
		P.blinkTimer = P.blinkFreq;
		g_body.eyeStuck = fmaxf(before - f, 0);
		if (g_body.eyeStuck < 9000) g_body.blurTimer = fmaxf(g_body.blurTimer, (9000 - g_body.eyeStuck) * 0.5f);
		if (g_body.eyeStuck < 9000 && before >= 9000) hudMessage("The eyedrops are causing your eyes to tear up.", 6);
	}
}

const char* bodyUpdate(World* w, bool sprintHeld, float dt)
{
	float f = FRAMES(dt);
	const char* death = NULL;

	if (g_body.superman) {
		g_body.supermanTimer += f;
		g_body.shake = sinf(g_body.supermanTimer / 5 * DEG2RAD) * (g_body.supermanTimer / 1500);
		g_body.blurTimer = 500;
		if (g_body.supermanTimer > 70 * 50)
			death = "A Class D jumpsuit found in [DATA REDACTED]. Upon further examination, the jumpsuit was found to be filled with 12.5 "
			        "kilograms of blue ash-like substance. Chemical analysis of the substance remains non-conclusive. Most likely related "
			        "to SCP-914.";
	}
	if (g_body.deathTimer > 0 && (g_body.deathTimer -= f) < 1) death = g_body.deathMessage;
	if (g_body.explosionTimer > 0) {
		float was = g_body.explosionTimer, t = g_body.explosionTimer += f;
		if (was < 5) {
			sfxPlay("ending/gateb/nuke1", 1.0f);
			g_body.shake = 10;
			g_body.explosionTimer = 5;
		} else if (t < 140) {
			g_body.shake += (t / 60 - g_body.shake) * fminf(1, f / 50);
		} else {
			g_body.shake = fminf(t / 20, 20);
			g_body.lightFlash = fminf((t - 140) / 10, 5);
			if (was < 140) {
				P.blinkTimer = 1;
				sfxPlay("ending/gateb/nuke2", 1.0f);
				for (int i = 0; i < 30; i++) {
					float at[3] = { P.pos[0] + frand(-0.5f, 0.5f), P.pos[1] - frand(0.2f, 1.5f), P.pos[2] + frand(-0.5f, 0.5f) };
					Particle* q = fxParticle(at, PART_SMOKE, frand(0.2f, 0.6f), 0, 350);
					q->speed = frand(0.05f, 0.07f);
					fxAim(q, -90, 0);
				}
			}
		}
		if (g_body.explosionTimer > 160) death = g_body.deathMessage;
	}

	if (g_wear.staminaEffectTime > 0 && (g_wear.staminaEffectTime -= dt) <= 0) g_wear.staminaEffect = 1.0f;
	if (!pdActive() && sprintHeld) {
		if (P.stamina < 5) breathe(0, 1.0f);
		else if (P.stamina < 50) breathe(1 + rand() % 3, fminf((70 - P.stamina) / 70, 1));
	}
	if (g_wear.vest == 2) P.stamina = fminf(P.stamina, 60);
	if (g_wear.ring714) P.stamina = fminf(P.stamina, 10);
	else if (g_wear.gasMask == 2 || g_wear.mask1499 == 2 || g_wear.hazmat == 2) P.stamina = fminf(100, P.stamina + (100 - P.stamina) * 0.01f * f);
	if (g_wear.hazmat == 1) P.stamina = fminf(60, P.stamina);

	const char* d = diseases(dt);
	if (!death) death = d;

	if (P.injuries > 1) {
		g_body.blurTimer = fmaxf(fmaxf(sinf(seconds() * 10 * DEG2RAD) * P.bloodloss * 30, P.bloodloss * 2 * (2 - P.crouchState)), g_body.blurTimer);
		float before = P.bloodloss;
		if (!locketHolds() && g_wear.timer427 < 70 * 360) P.bloodloss = fminf(P.bloodloss + fminf(P.injuries, 3.5f) / 300 * f, 100);
		if (before <= 60 && P.bloodloss > 60) hudMessage("You are feeling faint from the amount of blood you have lost.", 4);
	}
	if (P.bloodloss > 0) {
		if (frand(0, 200) < fminf(P.injuries, 4) * f) drip(w, DECAL_DRIP + rand() % 2, frand(0.03f, 0.08f) * fminf(P.injuries, 3));
		g_body.zoom = fmaxf(g_body.zoom, (sinf(seconds() * 50 * DEG2RAD) + 1) * P.bloodloss * 0.2f);
		if (P.bloodloss > 60) P.crouch = true;
		if (P.bloodloss >= 100 && !death) {
			g_body.heartVolume = 0;
			death = g_body.deathMessage[0] ? g_body.deathMessage : "Subject D-9341 died of blood loss.";
		} else if (P.bloodloss > 80) {
			g_body.heartRate = fmaxf(150 - (P.bloodloss - 80) * 5, g_body.heartRate);
			g_body.heartVolume = fmaxf(g_body.heartVolume, 0.75f + (P.bloodloss - 80) * 0.0125f);
		} else if (P.bloodloss > 35) {
			g_body.heartRate = fmaxf(70 + P.bloodloss, g_body.heartRate);
			g_body.heartVolume = fmaxf(g_body.heartVolume, (P.bloodloss - 35) / 60);
		}
	}
	if (g_wear.healTimer > 0) {
		g_wear.healTimer -= dt;
		P.bloodloss = fminf(P.bloodloss + 0.005f * f, 100);
		P.injuries = fmaxf(P.injuries - dt / 30, 0);
	}

	d = locket(w, dt);
	if (!death) death = d;
	d = infection(w, dt);
	if (!death) death = d;
	d = smoke(dt);
	if (!death) death = d;
	vomiting(w, dt);
	mind(dt);

	if (g_body.heartVolume > 0) {
		g_body.heartTimer -= f;
		if (g_body.heartTimer <= 0) {
			sfxPlay("character/d9341/heartbeat", fminf(g_body.heartVolume, 1));
			g_body.heartTimer = 70 * (60 / fmaxf(g_body.heartRate, 1));
		}
		g_body.heartVolume = fmaxf(g_body.heartVolume - f * 0.05f, 0);
	}
	g_body.heartRate = toward(70, g_body.heartRate, 200, dt);

	g_body.shake = fmaxf(g_body.shake - f / 10, 0);
	g_body.zoom = fmaxf(g_body.zoom - f, 0);
	g_body.lightFlash = fmaxf(g_body.lightFlash - dt, 0);
	g_body.blur = fminf(toward(0, g_body.blur, 20, dt), 0.95f);
	if (g_body.blurTimer > 0) {
		g_body.blur = fmaxf(fminf(0.95f, g_body.blurTimer / 1000), g_body.blur);
		g_body.blurTimer = fmaxf(g_body.blurTimer - f, 0);
	}
	if (g_body.deafTimer > 0) g_body.deafTimer -= f;
	audioSetDeaf(g_body.deafTimer > 0);
	return death;
}

void bodyFootstep(World* w, bool running)
{
	char snd[24];
	float quiet = P.crouch ? 0.4f : 1.0f;
	switch (g_body.stepKind) {
	case STEP_POCKET: snprintf(snd, sizeof(snd), "step/steppd%d", 1 + rand() % 3); quiet = P.crouch ? 0.6f : 1; break;
	case STEP_FOREST: snprintf(snd, sizeof(snd), "step/stepforest%d", 1 + rand() % 3); quiet = P.crouch ? 0.6f : 1; break;
	default: {
		float probe[3] = { P.pos[0], P.pos[1] + 0.3f, P.pos[2] };
		bool metal = g_body.stepKind == STEP_NORMAL && worldFloorMetal(w, probe);
		snprintf(snd, sizeof(snd), "step/%s%s%d", running ? "run" : "step", metal ? "metal" : "", 1 + rand() % 8);
	}
	}
	sfxPlay(snd, quiet);
}

void bodyFall(void)
{
	g_body.fallTimer = -1;
	g_body.deadTime = g_body.deadDrop = 0;
	g_body.deadY = playerEyeHeight();
	g_body.deadAnim = rand() % 2;
}

void bodyDied(void)
{
	sfxStop(g_body.breathChan);
	g_body.breathChan = -1;
	g_body.deadTime = 0;
	g_body.deadDrop = 0;
	if (g_body.fallTimer >= 0) g_body.deadY = playerEyeHeight();
	g_body.deadAnim = rand() % 2;
	sfxPlay("character/d9341/damage1", 1.0f);
}

void bodyDeadCamera(World* w, float dt)
{
	g_body.deadTime += dt;
	float at[3] = { P.pos[0], g_body.deadY, P.pos[2] };
	float floor = worldRayDown(w, at, 8.0f);
	if (!isfinite(floor)) floor = P.pos[1] - 0.32f;
	if (g_body.deadY > floor + 0.12f) {
		g_body.deadDrop += 0.002f * FRAMES(dt);
		g_body.deadY = fmaxf(g_body.deadY - g_body.deadDrop * FRAMES(dt), floor + 0.12f);
		P.pitch = toward(g_body.deadAnim ? -55 : 55, P.pitch, 40, dt);
	}
	g_body.blur = fminf(0.95f, g_body.deadTime * 0.25f);
}

void bodyView(BodyView* v)
{
	float sh = P.shake * DEG2RAD;
	v->up = P.dead ? 0 : sinf(sh) / (20 + P.crouchState * 20) * 0.6f;
	v->roll = P.dead ? 0 : fmaxf(fminf(sinf(sh / 2) * 2.5f * fminf(P.injuries + 0.25f, 3), 8), -8);
	v->pitch = frand(-g_body.shake, g_body.shake);
	v->yaw = frand(-g_body.shake, g_body.shake);
	v->up += g_body.eyeUp;
	v->roll += g_body.eyeRoll;
	v->zoom = fminf(1 + g_body.zoom / 400, 1.1f);
	if (pdActive() && !P.dead) v->roll += pdSway() * sinf(seconds() * 6.7f * DEG2RAD) * 30;
}

bool bodyShoot(World* w, const float from[3], float hitChance, bool marks)
{
	fxMuzzleFlash(from);
	if (g_cheats.god) return false;
	float mid[3] = { g_player.pos[0], playerEyeHeight() - 0.2f, g_player.pos[2] };
	if (rand() / (float)RAND_MAX <= hitChance) {
		static const char* vest[8] = { "A bullet penetrated your vest, making you gasp.", "A bullet penetrated your vest, making you gasp.",
			                           "A bullet penetrated your vest, making you gasp.", "A bullet penetrated your vest, making you gasp.",
			                           "A bullet penetrated your vest, making you gasp.", "A bullet hit your left leg.",
			                           "A bullet hit your right leg.", "A bullet struck your neck, making you gasp." };
		static const char* bare[6] = { NULL, "A bullet hit your left leg.", "A bullet hit your right leg.", "A bullet hit your right shoulder.",
			                           "A bullet hit your left shoulder.", "A bullet hit your right shoulder." };
		const char* msg;
		g_player.yaw += rand() % 7 - 3;
		g_player.pitch += rand() % 7 - 3;
		sfxPlay("general/bullethit", 1.0f);
		g_body.blurTimer = 500;
		if (g_wear.vest == 1) {
			int k = rand() % 8;
			msg = vest[k];
			if (k < 5 || k == 7) g_player.stamina = 0;
			g_player.injuries += k < 5 ? frand(0.1f, 0.5f) : k < 7 ? frand(0.8f, 1.2f) : frand(1.2f, 1.6f);
		} else if (g_wear.vest) {
			bool some = rand() % 10 == 0;
			msg = some ? "A bullet hit your chest. The vest absorbed some of the damage."
			           : "A bullet hit your chest. The vest absorbed most of the damage.";
			g_player.injuries += some ? frand(0.8f, 1.1f) : frand(0.1f, 0.5f);
		} else {
			int k = rand() % 6;
			if (!k) return true;
			msg = bare[k];
			g_player.injuries += k == 5 ? frand(2.5f, 4) : frand(0.8f, 1.2f);
		}
		if (g_hud.messageTime < 4) hudMessage(msg, 6);
		if (g_wear.vest && g_player.injuries >= 5 && rand() % 3 == 0) return true;
		g_player.injuries = fminf(g_player.injuries, 4);
		return false;
	}
	if (!marks) return false;
	float dir[3] = { mid[0] - from[0], mid[1] - from[1], mid[2] - from[2] };
	float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]), near = 0, far = 2.5f;
	if (len < 0.01f) return false;
	float at[3];
	for (int step = 0; step < 9; step++) {
		float t = step ? (near + far) / 2 : far;
		for (int i = 0; i < 3; i++) at[i] = mid[i] + dir[i] / len * t;
		bool clear = worldLineOfSight(w, mid, at);
		if (!step && clear) return false;
		if (step) *(clear ? &near : &far) = t;
	}
	for (int i = 0; i < 3; i++) at[i] = mid[i] + dir[i] / len * (near - 0.01f);
	sfxPlay3D("general/bulletmiss", at, 0.4f, 1.0f);
	fxBurst(at, PART_SMOKE, 3, 0.02f, 0.01f, 80);
	float yaw = roundf(atan2f(-dir[0], -dir[2]) * 180 / (float)M_PI / 90) * 90;
	Decal* d = fxDecal(DECAL_BULLET + rand() % 2, at, 0, yaw, frand(0.028f, 0.034f));
	d->life = 70 * 20;
	d->blend = FX_MULTIPLY;
	d->rgb[0] = d->rgb[1] = d->rgb[2] = 255;
	return false;
}
