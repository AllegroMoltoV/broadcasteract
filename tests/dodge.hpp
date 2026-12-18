// SPDX-License-Identifier: GPL-2.0-or-later
// Included by the portable integration probe. Observe the public output of the unmodified ZIP.
void dodgeTests(obs_source_t *source, obs_source_t *input)
{
	const bool measureAge = GetEnvironmentVariableW(L"ACT_AGE", nullptr, 0) != 0;
	const bool shots = GetEnvironmentVariableW(L"ACT_SHOTS", nullptr, 0) != 0;
	for (auto scenario : {"still", "move", "thin", "alpha", "lost"}) {
		std::string name = scenario;
		bool move = name == "move", thin = name == "thin", alpha = name == "alpha", lost = name == "lost";
		unsigned start = 0, sounds = 0, peakOps = 0, before = 0, lastScore = 0;
		bool valid = true, delayed = false;
		float target = 0;
		uint64_t epoch = 0;
		graphics([&] {
			if (measureAge && !GetEnvironmentVariableW(L"ACT_BASELINE", nullptr, 0))
				game->timeline = std::make_unique<Game::Timeline>();
			fixture->moving = false;
			fixture->x = 208;
			fixture->span = thin ? 4 : 320;
			fixture->opacity = alpha ? 0 : 1;
			game->maxJs = game->maxDraw = game->maxPrepare = game->drew = 0;
			before = game->session;
			epoch = game->sound.published.load();
			game->observe = [&] {
				auto n = game->completed;
				if (measureAge && shots && n % 10 == 5) {
					if (game->timeline)
						game->row()->shot = stamp();
					obs_queue_task(OBS_TASK_UI, [](void *) { obs_frontend_take_screenshot(); }, nullptr, false);
				}
				auto &batch = game->overlay.batch;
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
		obs_data_set_string(settings, "package", (dir / "dodge.zip").u8string().c_str());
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
			graphics([&] {
				remove = lost && !removed && start && game->completed >= start + 31;
				done = game->session > before && game->stage == Game::Stage::Idle &&
				       game->command == Game::Command::None;
			});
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
		if (measureAge) {
			std::unique_ptr<Game::Timeline> data;
			graphics([&] { data = std::move(game->timeline); });
			if (data) {
				LARGE_INTEGER freq;
				QueryPerformanceFrequency(&freq);
				std::ofstream file(dir / "ticks.csv");
				file << "hz,tick,generation,input,slot,submit,applied,start,capture,captured,read,ready,sent,check,checked,shot,status\n";
				for (auto &t : data->ticks)
					if (t.tick)
						file << freq.QuadPart << ',' << t.tick << ',' << t.generation << ',' << t.input
						     << ',' << t.slot << ',' << t.submit << ',' << t.applied << ',' << t.start
						     << ',' << t.capture << ',' << t.captured << ',' << t.read << ',' << t.ready
						     << ',' << t.sent << ',' << t.check << ',' << t.checked << ',' << t.shot
						     << ',' << t.status << '\n';
				std::ofstream marks(dir / "worker.csv");
				marks << "generation,frame,receive,begin,end,signal,signalled\n";
				for (auto &t : data->worker)
					if (t.receive)
						marks << t.generation << ',' << t.frame << ',' << t.receive << ',' << t.begin
						      << ',' << t.end << ',' << t.signal << ',' << t.signalled << '\n';
			}
			break;
		}
	}
}
