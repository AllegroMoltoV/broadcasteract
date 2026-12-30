// SPDX-License-Identifier: GPL-2.0-or-later
void volumeMix()
{
	// Reuse the same PCM as a MIDI instrument and an effect.
	constexpr unsigned bytes = AUDIO_OUTPUT_FRAMES * 12;
	MidiEvent notes[] = {{0,144,69,127,0},{1000,0,0,0,0}};
	LocalBank bank{};
	bank.data.reset(new uint8_t[bytes + sizeof notes]);
	memset(bank.data.get(), 16, bytes);
	memcpy(bank.data.get()+bytes, notes, sizeof notes);
	bank.items[0] = {Kind::Sound,0,bytes,48000,1};
	bank.items[1] = {Kind::Midi,bytes,sizeof notes,1,1};
	Batch b{};
	b.music = {1,Music::Play,1,0,1,0,1};
	b.music.tones[0] = {6,69,0,0};
	Soundboard reference, mixed;
	check(reference.play(b,bank),"reference WAV instrument");
	b.music.volume = .5f;
	b.bgm = {1,.5f};
	b.se = {1,.25f};
	b.count = 1;
	b.ops[0].kind = Kind::Sound;
	check(mixed.play(b,bank),"start game gains");
	float a[AUDIO_OUTPUT_FRAMES], c[AUDIO_OUTPUT_FRAMES];
	audio_output_data out{};
	uint64_t ts = 0;
	auto compare = [&](float bgm, float se) {
		out.data[0] = a;
		check(reference.mix(&ts,&out,1,48000) && a[256]!=0,"reference PCM");
		out.data[0] = c;
		check(mixed.mix(&ts,&out,1,48000,bgm,se),"mixed PCM");
		bool match = true;
		for (unsigned i=0;i<AUDIO_OUTPUT_FRAMES;++i)
			match &= c[i] == a[i]*.25f*bgm + 4112.f/32768*.25f*se;
		check(match,"WAV music and SE gain product");
	};
	compare(1,1);
	compare(0,.5f);
	compare(.5f,0);
	compare(0,0);
	compare(1,1);
	b.bgm = b.se = {};
	b.count = 0;
	check(mixed.play(b,bank) && mixed.player.gameGain==.5f && mixed.gameSe==.25f,"retain across play");
	mixed.stop();
	check(mixed.player.gameGain==1 && mixed.gameSe==1,"reset session gains");
}

void fadeMix()
{
	constexpr unsigned frames = AUDIO_OUTPUT_FRAMES;
	constexpr float block = frames/32000.f;
	LocalBank bank{};
	bank.data.reset(new uint8_t[6 + frames*2]);
	const int16_t pcm[] = {4096,2048,6144};
	memcpy(bank.data.get(),pcm,6);
	memset(bank.data.get()+6,8,frames*2);
	bank.items[0] = {Kind::Sound,0,6,8000,1};
	bank.items[1] = {Kind::Sound,6,frames*2,32000,1};
	Soundboard board;
	Batch batch{};
	batch.se = {1,.5f};
	batch.count = 3;
	for (unsigned i=0;i<3;++i) batch.ops[i].kind = Kind::Sound;
	batch.ops[0].playback = {1,1,0};
	batch.ops[1].playback = {2,1,.5f};
	batch.ops[2].id = 1;
	batch.fadeCount = 1;
	batch.fades[0] = {1,{1,2*block}};
	float error = 0;
	unsigned consumed = 0;
	auto render = [&](float begin, float end, float dock, unsigned expected) {
		check(board.play(batch,bank),"apply effect update");
		float data[frames]{};
		audio_output_data out{};
		out.data[0]=data;
		uint64_t ts=0;
		check(board.mix(&ts,&out,1,32000,1,dock),"loop mix");
		for (unsigned i=0;i<frames;++i) {
			float gain = begin+(end-begin)*i/frames;
			float target = (pcm[((consumed+i)/4)%3]*(gain+.5f)+(consumed?0:2056))/32768.f*.5f*dock;
			error = (std::max)(error,std::abs(target-data[i]));
		}
		consumed += frames;
		unsigned live = 0;
		for (auto &v : board.voices) live += v.ticket.load()!=0;
		check(live==expected,"independent effect slots");
		batch.count = 0;
	};
	render(0,.5f,.5f,2);
	batch.fades[0]={1,{0,2*block}};
	render(.5f,.25f,1,2);
	batch.fades[0]={1,{1,2*block}};
	render(.25f,.625f,0,2);
	batch.fadeCount=0;
	render(.625f,1,1,2);
	batch.fadeCount=1;
	batch.fades[0]={1,{0,block}};
	render(1,0,1,1);
	blog(LOG_INFO,"ACT fade frames=%u max_error=%.9g",consumed,error);
	check(error<1e-6f,"effect ramp PCM");
	batch.fadeCount=0;
	batch.count=7;
	for (unsigned i=0;i<7;++i) {
		batch.ops[i].kind=Kind::Sound;
		batch.ops[i].id=0;
		batch.ops[i].playback={i+3,1,.25f};
	}
	check(board.play(batch,bank),"reuse seven slots");
	batch.count=1;
	check(!board.play(batch,bank),"reject ninth effect");
	batch.count=0;
	batch.fadeCount=1;
	batch.fades[0]={1,{0,0}};
	check(board.play(batch,bank),"ignore old ID");
	float data[frames]{};
	audio_output_data out{};
	out.data[0]=data;
	uint64_t ts=0;
	check(board.mix(&ts,&out,1,32000) && board.voices[0].ticket && board.voices[0].gain.value==.25f,
	      "old stop cannot affect reused slot");
	board.stop();
	check(!board.mix(&ts,&out,1,32000),"stop all loops");
}

void musicProbe(obs_source_t *source, obs_scene_t *scene)
{
	volumeMix();
	fadeMix();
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
	for (auto mode : {"silent","standard","fade","sample"}) {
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
			const bool sample = !strcmp(mode,"sample");
			std::lock_guard guard(game->sound.player.lock);
			check(game->sound.player.gameGain==(sample?.5f:1.f) && game->sound.gameSe==(sample?.25f:1.f),
			      "worker gain after track switch");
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
	auto settings = obs_source_get_settings(source);
	auto other = obs_source_create("broadcasteract","Second registration",settings,nullptr);
	obs_data_release(settings);
	auto item = obs_scene_add(scene,other);
	auto second = static_cast<Game *>(obs_obj_get_data(other));
	for (int i=0;i<60 && second->status!=1;++i) Sleep(50);
	game->request("start");
	second->request("start");
	check(wait(2),"first registration running");
	for (int i=0;i<60 && second->status!=2;++i) Sleep(50);
	check(second->status==2,"second registration running");
	uint64_t firstFrame=0, secondFrame=0;
	graphics([&]{ firstFrame=game->completed; secondFrame=second->completed; });
	auto adjust = [&](obs_source_t *s,int bgm,int se,int beforeBgm,int beforeSe) {
		std::function<void()> action = [&] {
			auto main = static_cast<QWidget *>(obs_frontend_get_main_window());
			auto panel = main->findChild<QDockWidget *>("broadcasteract-controls");
			auto list = panel ? panel->findChild<QComboBox *>() : nullptr;
			auto music = panel ? panel->findChild<QSlider *>("common-bgm") : nullptr;
			auto fx = panel ? panel->findChild<QSlider *>("common-se") : nullptr;
			if (!list || !music || !fx) return check(false,"dock widgets");
			list->setCurrentIndex(list->findData(QString::fromUtf8(obs_source_get_uuid(s))));
			check(list->currentIndex()>=0 && music->value()==beforeBgm && fx->value()==beforeSe,"selected levels");
			music->setValue(bgm);
			fx->setValue(se);
		};
		obs_queue_task(OBS_TASK_UI,[](void *p){ (*static_cast<std::function<void()> *>(p))(); },&action,true);
	};
	Sleep(300);
	adjust(source,0,25,100,100);
	adjust(other,60,0,100,100);
	adjust(source,0,25,0,25);
	Sleep(300);
	graphics([&] {
		check(game->completed>firstFrame && second->completed>secondFrame && game->status==2 && second->status==2,
		      "both registrations continue");
	});
	for (auto s : {source,other}) {
		auto saved = obs_save_source(s);
		auto values = obs_data_get_obj(saved,"settings");
		auto copy = obs_source_create("broadcasteract","Restored registration",values,nullptr);
		auto port = static_cast<Game *>(obs_obj_get_data(copy))->dock;
		check(port->bgmPercent==(s==source?0:60) && port->sePercent==(s==source?25:0),"restore registration");
		obs_source_release(copy);
		obs_data_release(values);
		obs_data_release(saved);
	}
	game->request("stop");
	second->request("stop");
	check(wait(0),"stop first registration");
	obs_sceneitem_remove(item);
	obs_source_release(other);
}
