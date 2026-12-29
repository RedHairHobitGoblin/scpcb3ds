static const char* update939(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float dist = dist3(n->pos, pv->pos), f = FRAMES(dt);
	float head[3];
	centre(n, 0.6f, head);
	int voice = n->target < 0 ? 0 : n->target;
	char snd[32];
	if (strcmp(worldRoomAt(w, pv->pos), "room3storage")) n->state = 66;
	if (n->state >= 66) return NULL;
	bool clear = worldLineOfSight(w, head, pv->eye);
	switch (n->state) {
	case 0: npcAnimate(n, 290, 405, 0.1f, true, dt); break;
	case 1:
		if (n->frame >= 644 && n->frame < 683) {
			n->currSpeed = curve(n->speed * 0.05f, n->currSpeed, 10, dt);
			npcAnimate(n, 644, 683, 112 * n->currSpeed, false, dt);
			if (n->frame >= 682) n->frame = 175;
		} else {
			n->currSpeed = curve(0, n->currSpeed, 5, dt);
			npcAnimate(n, 175, 297, 0.22f, false, dt);
			if (n->frame >= 296) n->state = 2;
		}
		n->lastSeen = 0;
		npcForward(w, n, dt);
		break;
	case 2: {
		n->state2 = fmaxf(n->state2, n->timer - 3);
		float left = distXZ(n->pos, n->dest);
		n->currSpeed = curve(n->speed * 0.3f * fminf(left, 1), n->currSpeed, 10, dt);
		npcAnimate(n, 644, 683, 28 * n->currSpeed, true, dt);
		if (crossed(n, 664) || (n->prevFrame > 673 && n->frame < 654)) {
			playRand3D("step/scp/stepscp%d", 1, 4, n->pos, 12);
			if (rand() % 10 == 0 && !sfxPlaying(n->chan)) {
				snprintf(snd, sizeof(snd), "scp/939/%dlure%d", voice, 1 + rand() % 10);
				n->chan = sfxPlay3D(snd, head, 10, 1);
			}
		}
		npcFace(n, n->dest, 3.5f, dt);
		npcForward(w, n, dt);
		if (left < 0.4f) {
			if (++n->state2 > n->timer) n->state2 = n->timer - 3;
			n->state = 1;
		}
		break;
	}
	case 3:
		if (clear) {
			memcpy(n->enemy, pv->pos, sizeof(n->enemy));
			n->lastSeen = 70;
		}
		if (n->lastSeen <= 0 || g_cheats.noTarget) {
			n->state = 2;
			break;
		}
		if (n->frame >= 18 && n->frame < 68) {
			n->currSpeed = curve(0, n->currSpeed, 5, dt);
			npcAnimate(n, 18, 68, 0.5f, true, dt);
			if (crossed(n, 24) || crossed(n, 57)) {
				if (distXZ(n->enemy, n->pos) < 1.5f) {
					sfxPlay("general/slash1", 1.0f);
					g_body.blurTimer = 500;
					hurt(frand(1.5f, 2.5f) - g_wear.vest * 0.5f,
					     "\"All four (4) escaped SCP-939 specimens have been captured and recontained successfully. Three (3) of them made quite a "
					     "mess at Storage Area 6. A cleaning team has been dispatched.\"");
				} else {
					n->frame = 449;
				}
			}
		} else if (clear) {
			n->currSpeed = curve(n->speed, n->currSpeed, 20, dt);
			npcAnimate(n, 449, 464, 6 * n->currSpeed, true, dt);
			if (crossed(n, 452) || crossed(n, 459)) playRand3D("step/runmetal%d", 1, 8, n->pos, 12);
			if (distXZ(n->enemy, n->pos) < 1.1f) n->frame = 18;
		} else {
			n->currSpeed = curve(0, n->currSpeed, 5, dt);
			npcAnimate(n, 175, 297, 5 * n->currSpeed + 0.001f, true, dt);
		}
		npcFace(n, n->enemy, 70 / 15.0f, dt);
		npcForward(w, n, dt);
		n->lastSeen -= f;
		break;
	}

	const char* fix = worldTrigger(w, pv->pos);
	bool ignored = (!strcmp(fix, "939-1_fix") && voice == 0) || (!strcmp(fix, "939-3_fix") && voice == 2);
	if (n->state >= 3 || g_cheats.noTarget || ignored) return NULL;
	if (dist < 4 && clear) dist--;
	if (g_playerNoise * 1.2f > dist || dist < 1.5f) {
		if (n->state3 == 0) {
			snprintf(snd, sizeof(snd), "scp/939/%dattack%d", voice, 1 + rand() % 3);
			n->chan = sfxPlay3D(snd, head, 10, 1);
			sfxPlay("scp/939/attack", 1.0f);
			n->state3 = 1;
		}
		n->state = 3;
	} else if (g_playerNoise * 1.6f > dist) {
		if (n->state != 1 && n->reload <= 0) {
			snprintf(snd, sizeof(snd), "scp/939/%dalert%d", voice, 1 + rand() % 3);
			n->chan = sfxPlay3D(snd, head, 10, 1);
			n->frame = 175;
			n->reload = 70 * 3;
		}
		n->state = 1;
	}
	n->reload -= f;
	return NULL;
}

static bool hopCloser(const World* w, Npc* n, const float to[3], float lo, float hi)
{
	int r = rand() % (w->map.nrooms ? w->map.nrooms : 1);
	float c[3] = { w->map.rooms[r].gx * 8.0f, 0, -w->map.rooms[r].gy * 8.0f };
	float dx = fabsf(c[0] - n->pos[0]), dz = fabsf(c[2] - n->pos[2]);
	if (dx > 10 || dz > 10 || (dx < 1 && dz < 1)) return false;
	float d = distXZ(c, to);
	if (d >= distXZ(n->pos, to) || d < lo || d > hi) return false;
	memcpy(n->pos, c, sizeof(c));
	n->pathRoom = -1;
	npcSnapToFloor(w, n);
	return true;
}

static const char* update966(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float dist = dist3(n->pos, pv->pos), f = FRAMES(dt);
	float head[3];
	centre(n, 1.0f, head);
	if (dist > 24) {
		n->hidden = true;
		if (rand() % 600 == 0) hopCloser(w, n, pv->pos, 6, 100);
		return NULL;
	}
	n->hidden = g_wear.nvg == 0;
	n->reload -= f;
	if (n->hidden && dist < 1) {
		if (g_hud.messageTime <= 0 && n->reload <= 0) {
			static const char* near[6] = { "You feel something breathing right next to you.", "\"It feels like something's in this room with me.\"",
				                           "You feel like something is here with you, but you do not see anything.",
				                           "\"Is my mind playing tricks on me or is there someone else here?\"", "You feel like something is following you.",
				                           "You can feel something near you, but you are unable to see it. Perhaps its time is now." };
			hudMessage(near[rand() % 6], 8);
			n->reload = 20 * 70;
		}
	}
	if (n->state3 > 5 * 70) {
		if (n->state3 < 1000)
			for (int i = 0; i < MAX_NPCS; i++)
				if (s_npcs[i].active && s_npcs[i].type == NPC_966) s_npcs[i].state3 = 1000;
		if (n->state < 8) n->state = 8;
		n->state3 = 1000;
	}
	if (g_player.stamina < 10) n->state3 += f;
	else if (n->state3 < 900) n->state3 = fmaxf(n->state3 - f * 0.2f, 0);
	if (n->state != 10) n->lastSeen = 0;

	switch (n->state) {
	case 0:
		if (n->frame > 556) {
			npcAnimate(n, 628, 652, 0.25f, false, dt);
			if (n->frame > 651) n->frame = 2;
		} else {
			npcAnimate(n, 2, 214, 0.25f, false, dt);
			if (n->frame > 213) n->state = rand() % 3 == 0 && dist < 4 ? 1 + rand() % 4 : 5 + rand() % 2;
			if (dist < 2) n->state = 1 + rand() % 4;
		}
		n->currSpeed = 0;
		break;
	case 1:
	case 2:
		npcAnimate(n, 214, 257, 0.25f, false, dt);
		if (n->frame > 256) n->state = 0;
		if (crossed(n, 228)) playRand3D("scp/966/echo%d", 1, 3, head, 10);
		npcFace(n, pv->pos, 3.5f, dt);
		if (n->state3 < 900) {
			g_body.blurTimer = fmaxf(g_body.blurTimer, (sinf(n->frame) + 1) * 200 / fmaxf(dist, 1));
			if (g_wear.nvg) achvGive(ACHV_966);
			if (!g_wear.ring714 && g_wear.gasMask < 3 && g_wear.hazmat < 3 && dist < 16) {
				static const char* tired[4] = { "You feel exhausted.", "\"Could really go for a nap now...\"",
					                            "\"If I wasn't in this situation I would take a nap somewhere.\"", "You feel restless." };
				if (g_hud.messageTime <= 0 && g_wear.staminaEffect < 1.5f) hudMessage(tired[rand() % 4], 7);
				g_player.blinkEffect = fmaxf(g_player.blinkEffect, 1.5f);
				g_player.blinkEffectTime = 1000 / 70.0f;
				g_staminaDrain = 2;
			}
		}
		break;
	case 3:
	case 4: {
		bool first = n->state == 3;
		npcAnimate(n, first ? 257 : 332, first ? 332 : 457, 0.25f, false, dt);
		if (n->frame > (first ? 331 : 456)) n->state = 0;
		if (crossed(n, 271) || crossed(n, 301) || crossed(n, 314) || crossed(n, 354)) playRand3D("scp/966/idle%d", 1, 3, head, 10);
		npcFace(n, pv->pos, 3.5f, dt);
		break;
	}
	case 10:
		if (n->lastSeen == 0) {
			playRand3D("scp/966/echo%d", 1, 3, head, 10);
			n->lastSeen = 1;
		}
		if (n->frame > 557) {
			npcAnimate(n, 628, 652, 0.25f, false, dt);
			if (n->frame > 651) n->frame = n->prevFrame = 458 + rand() % 3 * 30;
		} else {
			float end = n->frame <= 487 ? 487 : n->frame <= 517 ? 517 : 557;
			npcAnimate(n, end == 487 ? 458 : end == 517 ? 488 : 518, end, 0.3f, false, dt);
			if (n->frame > end - 1) n->state = 8;
		}
		if (dist < 1 && (crossed(n, 470) || crossed(n, 500) || crossed(n, 527))) {
			playRand3D("general/slash%d", 1, 2, head, 10);
			hurt(frand(0.5f, 1.0f), "");
		}
		npcFace(n, pv->pos, 2.3f, dt);
		break;
	default:
		if (n->frame < 580 && n->frame > 214) {
			npcAnimate(n, 556, 580, 0.25f, false, dt);
			break;
		}
		if (n->currSpeed >= 0.005f) npcAnimate(n, 580, 628, n->currSpeed * 25, true, dt);
		else npcAnimate(n, 2, 214, 0.25f, true, dt);
		if (n->state == 8) {
			n->currSpeed = curve(n->speed, n->currSpeed, 10, dt);
			npcWalkTo(w, n, pv->pos, FRAMES(n->currSpeed), dt);
			if (dist < 1 && worldLineOfSight(w, head, pv->eye)) n->state = 10;
		} else {
			n->currSpeed = curve(n->speed * 0.5f, n->currSpeed, 20, dt);
			n->state2 -= f;
			if (n->state2 <= 0 || !memcmp(n->dest, s_mtfNone, sizeof(s_mtfNone))) {
				float a = frand(0, 2 * (float)M_PI);
				n->dest[0] = n->pos[0] + sinf(a) * 4;
				n->dest[1] = n->pos[1];
				n->dest[2] = n->pos[2] + cosf(a) * 4;
				n->state2 = 70 * frand(1, 4);
				if (rand() % 5 == 0) n->state = 0;
			}
			npcWalkTo(w, n, n->dest, FRAMES(n->currSpeed), dt);
		}
		if (crossed(n, 604) || crossed(n, 627)) playRand3D("step/scp/stepscp%d", 1, 4, n->pos, 7);
	}
	return NULL;
}

static bool clawPlayer(const Npc* n, const PlayerView* pv, const char* text)
{
	if (dist3(n->pos, pv->pos) >= 1.1f || turnTo(n, pv->pos) > 60) return false;
	bodyDamageSound(6, 9);
	hurt(frand(0.4f, 1.0f), text);
	return true;
}

static const char* updateZombie(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float dist = dist3(n->pos, pv->pos), f = FRAMES(dt);
	if (fabsf(pv->pos[1] - n->pos[1]) >= 4) return NULL;
	if (n->dead) {
		npcAnimate(n, 133, 157, 0.5f, false, dt);
		return NULL;
	}
	switch (n->state) {
	case 0:
		npcAnimate(n, 719, 777, 0.2f, false, dt);
		if (n->frame >= 777 && rand() % 700 == 0 && dist < 5) n->frame = 719;
		break;
	case 1:
		if (n->frame >= 682) {
			npcAnimate(n, 926, 935, 0.3f, false, dt);
			if (n->frame >= 935) n->state = 2;
		} else {
			npcAnimate(n, 155, 682, 1.5f, false, dt);
		}
		break;
	case 2: {
		float head[3];
		centre(n, 0.9f, head);
		if ((n->state3 -= f) < 0) {
			if (dist < 5 && worldLineOfSight(w, pv->eye, head)) n->state2 = 70 * 5;
			n->state3 = 70 * 3;
		}
		bool hunts = n->state2 > 0 && !g_cheats.noTarget;
		if (hunts) {
			sfxLoop3D(&n->chan, "scp/049/0492breath", n->pos, 6.0f, 0.6f);
			n->state2 -= f;
			if (dist < 0.7f) {
				n->state = 3;
				n->frame = rand() % 2 ? 2 : 66;
				break;
			}
		} else {
			sfxStop(n->chan);
			n->chan = -1;
		}
		n->currSpeed = curve(n->speed, n->currSpeed, 20.0f, dt);
		if ((npcWalkTo(w, n, pv->pos, FRAMES(n->currSpeed), dt) || s_noRoute) && !hunts) {
			n->currSpeed = 0;
			npcAnimate(n, 778, 926, 0.1f, true, dt);
			break;
		}
		npcAnimate(n, 936, 1017, n->currSpeed * 60, true, dt);
		if (n->currSpeed > 0.005f && (crossed(n, 977) || (n->prevFrame > 1010 && n->frame < 940)))
			playRand3D("character/mtf/step%d", 1, 3, n->pos, 8.0f);
		break;
	}
	case 3: {
		if (g_cheats.noTarget) n->state = 2;
		bool first = n->frame < 66;
		npcAnimate(n, first ? 2 : 66, first ? 65 : 132, 0.7f, false, dt);
		if (crossed(n, first ? 23 : 90))
			clawPlayer(n, pv, "Subject D-9341. Cause of death: multiple lacerations and severe blunt force trauma caused by an instance of SCP-049-2.");
		if (n->frame >= (first ? 65 : 132)) n->state = 2;
		break;
	}
	}
	return NULL;
}

static const char* update008(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float dist = dist3(n->pos, pv->pos), f = FRAMES(dt);
	if (n->dead) {
		sfxStop(n->chan);
		n->chan = -1;
		npcAnimate(n, 344, 363, 0.5f, false, dt);
		return NULL;
	}
	switch (n->state) {
	case 0: n->frame = 11; break;
	case 1:
		npcAnimate(n, 11, 32, 0.1f, false, dt);
		if (n->frame >= 29) n->state = 2;
		break;
	case 2: {
		bool sees = npcSeesPlayer(w, n, false) == 1;
		n->state2 = sees ? 70 * 2 : fmaxf(n->state2 - f, 0);
		sfxLoop3D(&n->chan, "scp/049/0492breath", n->pos, 10.0f, 1.0f);
		n->currSpeed = curve(n->speed * 0.7f, n->currSpeed, 20.0f, dt);
		bool stopped = npcWalkTo(w, n, pv->pos, FRAMES(n->currSpeed), dt) || s_noRoute;
		if (n->state2 > 0) {
			n->state3 = 0;
			if (dist < 1 && turnTo(n, pv->pos) <= 60) n->state = 3;
		} else if (dist > HIDE_DISTANCE && (n->state3 += f) >= 70 * (15 + 10 * g_difficulty.aggressive)) {
			n->state3 = 0;
			n->timer = 70 * 6 * 60;
			n->state = 4;
			break;
		}
		if (stopped && n->state2 <= 0) {
			n->currSpeed = 0;
			npcAnimate(n, 323, 344, 0.2f, true, dt);
			break;
		}
		npcAnimate(n, 64, 93, n->currSpeed * 30, true, dt);
		if (n->currSpeed > 0.005f && (crossed(n, 80) || (n->prevFrame > 92 && n->frame < 65))) playRand3D("step/step%d", 1, 8, n->pos, 8.0f);
		break;
	}
	case 3:
		npcAnimate(n, 126, 165, 0.4f, false, dt);
		if (crossed(n, 146)) {
			if (clawPlayer(n, pv, "Subject D-9341. Cause of death: multiple lacerations and severe blunt force trauma caused by [DATA EXPUNGED], who was infected with SCP-008. Said subject was located by Nine-Tailed Fox and terminated."))
				g_wear.infect += 1 + g_difficulty.aggressive;
		} else if (n->frame >= 164) {
			if (dist < 1.1f && turnTo(n, pv->pos) <= 60) n->frame = 126;
			else n->state = 2;
		}
		break;
	case 4:
		n->hidden = true;
		sfxStop(n->chan);
		n->chan = -1;
		n->timer = fmaxf(n->timer - f * (1 + g_difficulty.aggressive), 0);
		n->pos[0] = n->pos[2] = 0;
		n->pos[1] = -500;
		if (n->timer > 0 || !reachable(w, pv->pos) || rand() % (50 - 20 * g_difficulty.aggressive) || !roomTwoAway(w, pv->pos, n->pos)) break;
		n->hidden = n->placed = false;
		n->npath = 0;
		n->pathRoom = -1;
		n->state = 2;
		n->state3 = 0;
		break;
	}
	return NULL;
}

static const char* update066(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float dist = distXZ(n->pos, pv->pos), f = FRAMES(dt);
	float away = atan2f(pv->pos[0] - n->pos[0], pv->pos[2] - n->pos[2]) / DEG2RAD;
	switch (n->state) {
	case 0:
		if (dist > 20) {
			npcAnimate(n, 451, 612, 0.2f, true, dt);
			if ((n->state2 -= f) <= 0) {
				hopCloser(w, n, pv->pos, 0, 1000);
				n->state2 = 350;
			}
		} else if (dist < 8) {
			n->want = frand(1, 2.5f);
			n->state = 1;
		}
		break;
	case 1:
		if (n->frame < 451) {
			float now = (n->frame - 2) / 1.2445f, want = remainderf(away - n->yaw, 360);
			now += remainderf(want - now, 360) * fminf(1, f / 15);
			n->frame = fmodf(now + 360, 360) * 1.2445f + 2;
		} else {
			npcAnimate(n, 636, 646, 0.4f, false, dt);
			if (n->frame >= 646) n->frame = 2;
		}
		if (rand() % 700 == 0) playRand3D("scp/066/eric%d", 1, 3, n->pos, 8);
		if (dist < 1 + n->want) {
			n->state = 2 + rand() % 2;
			n->state2 = 0;
		}
		break;
	case 2:
		if (n->frame < 647) {
			float now = remainderf((n->frame - 2) / 1.2445f, 360);
			now -= now * fminf(1, f / 5);
			n->frame = fabsf(now) < 5 ? 647 : fmodf(now + 360, 360) * 1.2445f + 2;
		} else if (n->frame >= 683) {
			if (n->state2 == 0) {
				if (rand() % 2) playRand3D("scp/066/eric%d", 1, 3, n->pos, 8);
				else playRand3D("scp/066/notes%d", 1, 6, n->pos, 8);
				switch (rand() % 6) {
				case 0:
					n->chan2 = sfxPlay3D("scp/066/beethoven", n->pos, 15, 1);
					g_body.deafTimer = 70 * (g_difficulty.aggressive ? 60 : 45);
					g_body.shake = 10;
					break;
				case 1: n->state3 = frand(700, 1400); break;
				case 2:
					for (int i = 0; i < w->ndoors; i++)
						if (worldDoorOpenable(&w->doors[i]) && fabsf(w->doors[i].x - n->pos[0]) < 16 && fabsf(w->doors[i].z - n->pos[2]) < 16)
							worldToggleDoor(w, i);
					break;
				case 3:
					g_body.shake = 5;
					fxFloorDecal(w, DECAL_CORROSION_SMALL, n->pos, 0.3f);
					sfxPlay("general/bodyfall", 1);
					if (dist < 0.8f) hurt(frand(0.3f, 0.5f), "");
					break;
				default: break;
				}
			}
			n->state2 += f;
			if (n->state2 > 70) {
				n->state = 3;
				n->state2 = 0;
			}
		} else {
			n->currSpeed = curve(n->speed * 1.5f, n->currSpeed, 10, dt);
			n->yaw += remainderf(away - n->yaw, 360) * fminf(1, f / 10);
			npcAnimate(n, 647, 683, n->currSpeed * 25, false, dt);
			npcSlide(w, n, sinf(n->yaw * DEG2RAD) * n->currSpeed * f, cosf(n->yaw * DEG2RAD) * n->currSpeed * f);
		}
		break;
	default:
		n->yaw += remainderf(away + n->reload - n->yaw, 360) * fminf(1, f / 10);
		n->currSpeed = curve(n->speed, n->currSpeed, 10, dt);
		npcSlide(w, n, -sinf(n->yaw * DEG2RAD) * n->currSpeed * f, -cosf(n->yaw * DEG2RAD) * n->currSpeed * f);
		if (rand() % 100 == 0) n->reload = frand(-20, 20);
		n->state2 += f;
		npcAnimate(n, 684, 647, -n->currSpeed * 25, n->state2 <= 250, dt);
		if (n->state2 > 250 && n->frame <= 647) {
			n->state = 0;
			n->state2 = 0;
		}
	}
	if (n->state > 1) {
		sfxLoop3D(&n->chan, "scp/066/rolling", n->pos, 20, 1);
	} else if (n->chan >= 0) {
		sfxStop(n->chan);
		n->chan = -1;
	}
	if (n->state3 > 0) {
		n->state3 -= f;
		g_body.dim = fmaxf(g_body.dim, fminf(fmaxf(n->state3 / 500, 0.01f), 0.6f));
		g_body.heartRate = fmaxf(g_body.heartRate, 130);
		g_body.heartVolume = fmaxf(g_body.heartVolume, fminf(n->state3 / 1000, 1));
	}
	if (sfxPlaying(n->chan2)) g_body.blurTimer = fmaxf(g_body.blurTimer, (5 - dist) * 300);
	return NULL;
}

static const char* update372(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float f = FRAMES(dt);
	if (pdActive() || w->isolated) return NULL;
	if (n->state <= 0) {
		n->hidden = true;
		if (g_player.blinkTimer < -5 && g_player.blinkTimer > -15 && frand(0, 50) < f) {
			float a = (pv->yaw + frand(-90, 90)) * DEG2RAD, d = frand(1.5f, 2);
			n->dest[0] = pv->pos[0] + sinf(a) * d;
			n->dest[1] = pv->pos[1] + 0.2f;
			n->dest[2] = pv->pos[2] - cosf(a) * d;
			n->hidden = false;
			n->state = 1;
			n->state2 = frand(20, 60);
		}
		return NULL;
	}
	n->state3 += dt;
	n->pos[0] = n->dest[0] + frand(-0.005f, 0.005f);
	n->pos[1] = n->dest[1] + 0.3f + 0.1f * sinf(n->state3 * 8.7f);
	n->pos[2] = n->dest[2] + frand(-0.005f, 0.005f);
	npcAnimate(n, 32, 113, 0.4f, true, dt);
	float dx = n->pos[0] - pv->pos[0], dz = n->pos[2] - pv->pos[2];
	float side = dx * cosf(pv->yaw * DEG2RAD) + dz * sinf(pv->yaw * DEG2RAD);
	float ahead = dx * sinf(pv->yaw * DEG2RAD) - dz * cosf(pv->yaw * DEG2RAD);
	if (ahead > 0 && fabsf(side) < ahead * 1.2f) {
		achvGive(ACHV_372);
		if (rand() % 30 == 0 && !sfxPlaying(n->chan) && worldLineOfSight(w, pv->eye, n->pos)) {
			char snd[24];
			snprintf(snd, sizeof(snd), "scp/372/rustle%d", rand() % 3);
			n->chan = sfxPlay3D(snd, n->pos, 8, 0.3f);
		}
		float a = (pv->yaw + (side < 0 ? -80 : 80)) * DEG2RAD;
		n->dest[0] += sinf(a) * 0.03f * f;
		n->dest[2] -= cosf(a) * 0.03f * f;
		n->state2 -= f;
	}
	n->yaw = -pv->yaw;
	n->state2 -= f / 80;
	if (n->state2 <= 0) n->state = 0;
	return NULL;
}

static bool waypointAround(const World* w, const float from[3], float lo, float hi, const float player[3], float minDist, float out[3])
{
	int total = w->map.nrooms + w->ndoors, first = rand() % total;
	for (int i = 0; i < total; i++) {
		int k = (first + i) % total;
		float at[3];
		if (k < w->ndoors) memcpy(at, &w->doors[k].x, sizeof(at));
		else {
			const MapRoomPlacement* r = &w->map.rooms[k - w->ndoors];
			at[0] = r->gx * 8.0f;
			at[1] = r->y;
			at[2] = -r->gy * 8.0f;
		}
		float x = fabsf(at[0] - from[0]), z = fabsf(at[2] - from[2]);
		if (x <= lo || x >= hi || z <= lo || z >= hi || fabsf(at[1] - from[1]) > 1 || dist3(at, player) <= minDist) continue;
		memcpy(out, at, sizeof(at));
		return true;
	}
	return false;
}

static const char* update5131(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float f = FRAMES(dt), dist = dist3(n->pos, pv->pos);
	if (pdActive()) return NULL;
	if (!n->timer) {
		n->hidden = true;
		float c[3];
		if (frand(0, 200) >= f || !waypointAround(w, pv->pos, 3, 9, pv->pos, 0, c)) return NULL;
		memcpy(n->pos, c, sizeof(c));
		memcpy(n->dest, c, sizeof(c));
		n->enemy[0] = n->enemy[2] = 0;
		n->want = n->pos[1];
		n->hidden = false;
		n->lastSeen = 0;
		n->timer = 1;
		n->state2 = frand(15, 20) * 70;
		n->state = rand() % 4 - 1;
		if (n->state < 0) n->state = 0;
		n->target = rand() % 2;
		return NULL;
	}
	n->enemy[0] = curve(0, n->enemy[0], 10, dt);
	n->enemy[2] = curve(0, n->enemy[2], 10, dt);
	if (frand(0, 100) < f) {
		bool reach = rand() % 5 == 0;
		n->enemy[0] = reach ? (pv->pos[0] - n->pos[0]) * 0.9f : frand(0.1f, 0.5f);
		n->enemy[2] = reach ? (pv->pos[2] - n->pos[2]) * 0.9f : frand(0.1f, 0.5f);
	}
	float head[3];
	centre(n, 1.0f, head);
	bool noticed = !n->lastSeen && playerSees(w, pv, head);
	if (n->state != 1) npcAnimate(n, n->target ? 75 : 2, n->target ? 124 : 74, 0.2f, true, dt);
	if (n->state == 0) {
		if (n->lastSeen) {
			npcFace(n, pv->pos, 1.75f, dt);
			if (dist < 4) n->state = 1 + rand() % 2;
		} else if (dist < 6 && noticed && rand() % 5 == 0) {
			n->lastSeen = 1;
			sfxPlay(rand() % 2 ? "scp/513/bell2" : "scp/513/bell3", 1);
		}
	} else {
		if (noticed) {
			n->lastSeen = 1;
			sfxPlay(rand() % 2 ? "scp/513/bell2" : "scp/513/bell3", 1);
		}
		if (distXZ(n->pos, n->dest) > 1.0f || waypointAround(w, n->pos, 1, 8, pv->pos, dist, n->dest)) {
			n->currSpeed = curve(0.05f * fmaxf((7 - dist) / 7, 0), n->currSpeed, 15, dt);
			npcFace(n, n->dest, 4.6f, dt);
			float step = n->currSpeed * f + (frand(0, 200) < f ? 0.5f : 0);
			n->pos[0] -= sinf(n->yaw * DEG2RAD) * step;
			n->pos[2] -= cosf(n->yaw * DEG2RAD) * step;
		}
		if (n->state == 1) npcAnimate(n, n->target ? 195 : 125, n->target ? 264 : 194, n->currSpeed * 20, true, dt);
	}
	n->state3 += dt;
	n->pos[1] = n->want + 0.1f * sinf(n->state3 * 2.2f);
	n->state2 -= dist < 4 ? f * 5 : f;
	if (n->state2 <= 0) n->timer = 0;
	return NULL;
}

static const char* update1048a(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float dist = dist3(n->pos, pv->pos);
	npcAnimate(n, 1, 100, 0.3f, true, dt);
	if (dist > 1.0f && dist < 12.0f) npcWalkTo(w, n, pv->pos, FRAMES(n->speed), dt);
	if (dist < 1.0f) {
		n->timer -= FRAMES(dt);
		if (n->timer <= 0) {
			sfxPlay3D("scp/1048a/shriek", n->pos, 10.0f, 1.0f);
			hurt(0.1f, "");
			n->timer = 70 * 6;
		}
	}
	return NULL;
}

static const char* updateTentacle(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float dist = dist3(n->pos, pv->pos);
	if (dist > HIDE_DISTANCE) return NULL;
	switch (n->state) {
	case 0:
		n->hidden = n->frame < 283;
		if (n->frame < 283) {
			if (dist < 2.5f) {
				n->frame = 284;
				sfxPlay("room/035chamber/tentaclespawn", 1.0f);
			}
			break;
		}
		npcFace(n, pv->pos, 25.0f / 70.0f * 10, dt);
		npcAnimate(n, 283, 389, 0.3f, false, dt);
		if (n->frame > 388) n->state = 1;
		break;
	case 1:
		sfxLoop3D(&n->chan2, "room/035chamber/tentacleidle", n->pos, 6.0f, 1.0f);
		if (dist < 1.8f && turnTo(n, pv->pos) < 20) n->state = 2;
		npcFace(n, pv->pos, 25.0f / 70.0f * 10, dt);
		npcAnimate(n, 33, 174, 0.3f, true, dt);
		break;
	case 2:
		if (n->frame > 33 && n->frame < 174) {
			npcAnimate(n, 33, 174, 2.0f, false, dt);
			break;
		}
		npcFace(n, pv->pos, 10.0f / 70.0f * 10, dt);
		if (n->frame > 33) {
			sfxStop(n->chan2);
			n->chan2 = -1;
			n->frame = 2;
			sfxPlay(rand() % 2 ? "room/035chamber/tentacleattack1" : "room/035chamber/tentacleattack2", 1.0f);
		}
		npcAnimate(n, 2, 32, 0.3f, false, dt);
		if (crossed(n, 5) && dist < 1.8f && turnTo(n, pv->pos) < 20) {
			float dmg = frand(1.0f, 1.5f) - g_wear.vest * 0.5f;
			hurt(dmg, "");
			bodyDamageSound(3, 4);
			if (pv->injuries + dmg > 3.0f && !strcmp(worldRoomAt(w, n->pos), "room2offices"))
				return "\"One large and highly active tentacle-like appendage seems to have grown outside the dead body of a scientist "
				       "within office area [REDACTED]. Its level of aggression is unlike anything we've seen before - it looks like it "
				       "has beaten some unfortunate Class D to death at some point during the breach.\"";
			if (pv->injuries + dmg > 3.0f)
				return "\"We will need more than the regular cleaning team to take care of this. Two large and highly "
				       "active tentacle-like appendages seem to have formed inside the chamber. Their level of aggression is unlike anything we've "
				       "seen before - it looks like they have beaten some unfortunate Class D to death at some point during "
				       "the breach.\"";
		}
		if (n->frame >= 32) {
			n->state = 1;
			n->frame = 173;
		}
		break;
	}
	return NULL;
}

static const char* updateApache(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float f = FRAMES(dt), to[3], from[3];
	sfxLoop3D(&n->chan, "character/apache/propeller", n->pos, 25, 1);
	if (n->state < 4 || (n->state == 4 && n->state2 < 300)) n->frame = fmodf(n->frame + 20 * f, 360);
	if (n->state == 1 && !g_cheats.noTarget && fabsf(pv->pos[0] - n->pos[0]) < 30 && fabsf(pv->pos[2] - n->pos[2]) < 30 &&
	    fabsf(pv->pos[1] - n->pos[1]) < 20 && frand(0, 20) < f && worldLineOfSight(w, n->pos, pv->eye)) {
		n->state = 2;
		sfxPlay3D("alarm/alarm3", n->pos, 50, 1);
	}
	if (n->state == 2 && g_cheats.noTarget) n->state = 1;
	if (n->state == 4 && n->state2 < 300) {
		n->yaw -= 7 * f;
		n->state2 += 0.3f * f;
		float d = dist3(n->pos, n->enemy), step = fminf(0.001f * n->state2 * f, d);
		for (int k = 0; k < 3 && d > 0; k++) n->pos[k] += (n->enemy[k] - n->pos[k]) / d * step;
		if (d - step < 0.3f) {
			g_body.shake = fmaxf(g_body.shake, 3);
			sfxPlay(rand() % 2 ? "character/apache/crash1" : "character/apache/crash2", 1);
			n->state = 5;
		}
	}
	if (n->state != 2 && n->state != 3) return NULL;
	memcpy(to, n->state == 2 ? pv->eye : n->enemy, sizeof(to));
	float d = distXZ(to, n->pos);
	if (d > 55 || fabsf(to[1] - n->pos[1]) > 20) return NULL;
	float down = atan2f(n->pos[1] - to[1], d) / DEG2RAD, want = atan2f(-(to[0] - n->pos[0]), -(to[2] - n->pos[2])) / DEG2RAD;
	n->want = curve(down < 0 || down > 40 ? 40 : down, n->want, 40, dt);
	n->yaw += remainderf(want - n->yaw, 360) * fminf(1, f / 90);
	n->pos[1] = curve(to[1] + 8, n->pos[1], 70, dt);
	n->currSpeed = curve(fminf(d - 6.5f, 6.5f) * 0.008f, n->currSpeed, 50, dt);
	float a = n->yaw * DEG2RAD, p = n->want * DEG2RAD, step = n->currSpeed * f, drift = n->state3 * 0.002f * f;
	n->pos[0] -= sinf(a) * cosf(p) * step + cosf(a) * drift;
	n->pos[1] -= sinf(p) * step;
	n->pos[2] -= cosf(a) * cosf(p) * step - sinf(a) * drift;
	n->timer -= f;
	if (n->timer <= 0) {
		n->timer = 10;
		n->target = worldLineOfSight(w, n->pos, to);
	}
	n->state3 = curve(n->target == 1 ? 0 : -20, n->state3, 40, dt);
	n->reload -= f;
	float off = want - n->yaw;
	off -= floorf(off / 360) * 360;
	if (n->target != 1 || n->reload > 0 || d >= 20 || off >= 10) return NULL;
	n->reload = 5;
	from[0] = n->pos[0] - sinf(a) * 1.675f;
	from[1] = n->pos[1] + 0.207f - sinf(p) * 1.675f;
	from[2] = n->pos[2] - cosf(a) * 1.675f;
	sfxPlay3D("general/gunshot2", n->pos, 20, 1);
	fxMuzzleFlash(from);
	if (n->state == 3 || !bodyShoot(w, from, 10 / (d * d), true)) return NULL;
	return !strcmp(worldRoomAt(w, pv->pos), "exit1") ? "\"CH-2 to control. Shot down a runaway Class D at Gate B.\""
	                                                 : "\"CH-2 to control. Shot down a runaway Class D at Gate A.\"";
}

static void drawApache(const Npc* n, const C3D_Mtx* view, int uLoc, C3D_Tex* white)
{
	static Room part[3];
	static bool loaded;
	if (!loaded) {
		loaded = true;
		roomLoad(&part[0], "romfs:/models/apache.scr");
		roomLoad(&part[1], "romfs:/models/apacherotor.scr");
		roomLoad(&part[2], "romfs:/models/apacherotor2.scr");
	}
	C3D_Mtx body, mv;
	Mtx_Copy(&body, view);
	Mtx_Translate(&body, n->pos[0], n->pos[1], n->pos[2], true);
	Mtx_RotateY(&body, n->yaw * DEG2RAD, true);
	Mtx_RotateX(&body, -n->want * DEG2RAD, true);
	Mtx_RotateZ(&body, n->state3 * DEG2RAD, true);
	for (int i = 0; i < 5; i++) {
		Mtx_Copy(&mv, &body);
		if (i > 0 && i < 4) Mtx_RotateY(&mv, (n->frame + (i - 2) * 4) * DEG2RAD, true);
		if (i == 4) {
			Mtx_Translate(&mv, 0, 2.15f * 0.6f, 5.48f * 0.6f, true);
			Mtx_RotateX(&mv, -n->frame * DEG2RAD, true);
		}
		C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc, &mv);
		roomDraw(&part[i == 0 ? 0 : i < 4 ? 1 : 2], white, false);
		roomDraw(&part[i == 0 ? 0 : i < 4 ? 1 : 2], white, true);
	}
}
