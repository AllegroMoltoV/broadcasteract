// SPDX-License-Identifier: GPL-2.0-or-later
// Included by the portable integration probe. Observe the public output of the unmodified ZIP.
void dodgeTests(obs_source_t *source, obs_source_t *input, std::ostream &trace)
{
	for (auto scenario : {"still", "still40", "still60", "move", "thin", "alpha", "lost"}) {
		trace << "begin " << scenario << std::endl;
		std::string name = scenario;
		bool move = name == "move", thin = name == "thin", alpha = name == "alpha", lost = name == "lost";
		unsigned start = 0, sounds = 0, peakOps = 0, before = 0, lastScore = 0;
		bool valid = true, delayed = false;
		float target = 0;
		uint64_t epoch = 0;
		graphics([&] {
			game->delayAt = 21;
			game->delayMs = name == "still40" ? 40 : name == "still60" ? 60 : 0;
			fixture->moving = false;
			fixture->x = 208;
			fixture->span = thin ? 4 : 320;
			fixture->opacity = alpha ? 0 : 1;
			game->maxJs = game->maxDraw = game->maxPrepare = game->drew = 0;
			before = game->session;
			epoch = game->sound.published.load();
			game->observe = [&] {
				auto n = game->completed;
				if (game->delayMs && n == game->delayAt) {
					const auto &f = *game->visible;
					auto elapsed = stamp() - f.captured;
					valid &= f.frame == game->submitted && ms(elapsed) >= game->delayMs;
					blog(LOG_INFO, "ACT recovery %s frame=%llu age=%llu ready_ms=%.4f", scenario,
					     f.frame, game->tick - f.frame, ms(elapsed));
				}
				auto &batch = game->client->result.batch;
				peakOps = (std::max)(peakOps, batch.count);
				if (alpha && n == 15)
					fixture->opacity = 127.f / 255;
				if (alpha && n == 30)
					fixture->opacity = 128.f / 255;
				bool ping = false;
				for (unsigned i = 0; i < batch.count; ++i) {
					auto &op = batch.ops[i];
					if (op.kind == Kind::Text)
						lastScore = unsigned(atoi(op.text));
					if (op.kind == Kind::Sound) {
						if (!start)
							start = n;
						unsigned expected[] = {0, 15, 30, 60, 90, 105, 120, 150};
						valid &= sounds < 8 && n - start == expected[sounds];
						++sounds;
						ping = true;
					}
					if (op.kind == Kind::Image && op.r.w == 32 && op.r.h == 32) {
						float cx = op.r.x + 16;
						if (!target)
							target = cx;
						valid &= cx == target;
					}
				}
				if (!start)
					return;
				auto age = n - start;
				if (move && age == 32) {
					fixture->x = target < 552 ? 224 : 192;
				}
				if (move && age == 59)
					game->holdUntil = 3;
				if (move && age == 60) {
					delayed = game->tick - game->submitted == 3;
					game->holdUntil = 0;
					target = 0;
				}
				valid &= lastScore == unsigned(move && age >= 60);
				if (age == 60) {
					// Impact reads alpha once. Both processes use the same QPC clock.
					auto ready = stamp();
					const auto &reply = game->client->result;
					auto captured = game->visible->captured;
					auto sampled = reply.sampleTicks;
					valid &= ping && reply.replyFrame == game->visible->frame &&
						 reply.replyGeneration == game->session && captured > 0 &&
						 sampled >= captured && ready >= sampled;
					blog(LOG_INFO, "ACT impact %s frame=%llu sample_ms=%.4f ready_ms=%.4f",
					     scenario, reply.replyFrame, ms(sampled - captured), ms(ready - captured));
				}
			};
		});
		auto settings = obs_data_create();
		obs_data_set_string(settings, "package", (dir / "dodge.bactgame").u8string().c_str());
		obs_data_set_string(settings, "input", obs_source_get_uuid(input));
		obs_source_update(source, settings);
		obs_data_release(settings);
		// Count separated bursts, not the individual notes within a result jingle.
		struct Audio {
			unsigned silence = 4800, bursts = 0;
			float peak = 0;
		} audio;
		auto collect = +[](void *cookie, size_t, audio_data *data) {
			auto &a = *static_cast<Audio *>(cookie);
			auto samples = reinterpret_cast<float *>(data->data[0]);
			for (unsigned j = 0; j < data->frames; ++j) {
				float level = std::abs(samples[j]);
				a.peak = (std::max)(a.peak, level);
				if (level > 0.001f) {
					if (a.silence >= 4800)
						++a.bursts;
					a.silence = 0;
				} else
					++a.silence;
			}
		};
		obs_add_raw_audio_callback(0, nullptr, collect, &audio);
		auto props = obs_source_properties(source);
		obs_property_button_clicked(obs_properties_get(props, "start"), source);
		obs_properties_destroy(props);
		bool done = false, removed = false;
		for (int k = 0; k < 280 && !done; k++) {
			Sleep(50);
			bool remove = false;
			unsigned updates = 0;
			graphics([&] {
				updates = game->completed;
				remove = lost && !removed && start && game->completed >= start + 31;
				done = game->session > before && game->stage == Game::Stage::Idle &&
				       game->command == Game::Command::None;
			});
			// Sample outside the graphics task, roughly twice a second.
			if (k % 10 == 0 || done)
				trace << "progress " << scenario << " " << updates << std::endl;
			if (remove) {
				obs_source_remove(input);
				removed = true;
			}
		}
		Sleep(350);
		obs_remove_raw_audio_callback(0, collect, &audio);
		graphics([&] {
			game->observe = {};
			blog(LOG_INFO, "ACT dodge mix %s bursts=%u peak=%.5f", scenario, audio.bursts, audio.peak);
			if (!lost)
				valid &= audio.bursts == sounds;
			auto count = game->completed;
			blog(LOG_INFO,
			     "ACT dodge %s status=%u updates=%u first=%u sounds=%u score=%u ops=%u delay=%d js=%.4f prepare=%.4f draw=%.4f",
			     scenario, game->status.load(), count, start, sounds, lastScore, peakOps, int(delayed),
			     ms(game->maxJs), ms(game->maxPrepare), ms(game->maxDraw));
			valid &= start > 0 && (!alpha || start > 30) && !game->client && !game->visible &&
				 game->sound.published.load() - epoch == sounds;
			if (lost)
				valid &= removed && game->status == 4 && sounds == 3 && !lastScore;
			else
				valid &= game->status == 0 && sounds == (move ? 8 : 4) &&
					 count == start + (move ? 225 : 135) && (!move || delayed);
			check(done && valid, scenario);
		});
		trace << "end " << scenario << std::endl;
	}
}
