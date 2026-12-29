// SPDX-License-Identifier: GPL-2.0-or-later
void musicProbe(obs_source_t *source)
{
	auto wait = [](int status) {
		for (int i=0; i<60; ++i) {
			Sleep(50);
			if (game->status == status && game->command == Game::Command::None) return true;
		}
		return false;
	};
	struct Recording {
		std::vector<float> data;
		size_t used = 0;
	};
	for (auto mode : {"silent","standard","sample"}) {
		auto settings = obs_data_create();
		auto path = dir / (std::string(mode)+".bactgame");
		obs_data_set_string(settings,"package",path.u8string().c_str());
		obs_source_update(source,settings);
		obs_data_release(settings);
		check(wait(1),"music ready");
		Recording recording;
		recording.data.resize(48000*10);
		auto collect = +[](void *arg,size_t,audio_data *d) {
			auto &r = *static_cast<Recording *>(arg);
			if (d->frames <= r.data.size()-r.used) {
				memcpy(r.data.data()+r.used,d->data[0],d->frames*sizeof(float));
				r.used += d->frames;
			}
		};
		graphics([] { game->maxJs=0; });
		obs_add_raw_audio_callback(0,nullptr,collect,&recording);
		game->request("start");
		check(wait(2),"music start");
		measure(mode);
		graphics([&] {
			check(game->client && game->completed >= 120,"music updates");
			if (game->client)
				blog(LOG_INFO,"ACT MIDI %s updates=%llu worker_peak=%llu max_js_ms=%.4f bank=%u cost=%u",
				     mode,(unsigned long long)game->completed,(unsigned long long)game->client->peakBytes(),
				     ms(game->maxJs),game->client->bank->used,game->client->bank->cost());
		});
		game->request("stop");
		check(wait(0),"music stop");
		Sleep(500);
		obs_remove_raw_audio_callback(0,collect,&recording);
		float peak = 0, end = 0;
		for (size_t i=0; i<recording.used; ++i) {
			peak = std::max(peak,std::abs(recording.data[i]));
			if (i+4800 >= recording.used) end = std::max(end,std::abs(recording.data[i]));
		}
		blog(LOG_INFO,"ACT MIDI %s samples=%llu peak=%.5f tail=%.5f",mode,
		     (unsigned long long)recording.used,peak,end);
		check(recording.used>48000*4 && peak<1 && peak>.01 && !end,"music mix");
		game->request("reload");
		check(wait(1),"music reload");
		std::ofstream out(dir / (std::string(mode)+".f32"),std::ios::binary);
		out.write(reinterpret_cast<const char *>(recording.data.data()),recording.used*sizeof(float));
	}
}
