// SPDX-License-Identifier: GPL-2.0-or-later
// Included inside the probe's anonymous namespace.
Sweep sweep;
bool sweeping = false;
void observe(const Frame &f, double, double)
{
	auto row = game->channel->find(f.frame);
	if (row)
		sweep.seen.push_back({row->offset, row->video, row->video >= 0, f.mask});
}
void saveTrace(std::ostream &out, const std::string &name, Channel &ch)
{
	ch.dispose();
	check(WaitForSingleObject(ch.process.h, 3000) == WAIT_OBJECT_0, "worker released");
	for (auto &r : ch.history) {
		auto dt = [](int64_t a, int64_t b) {
			return a && b ? ms(a - b) : -1.;
		};
		out << name << ',' << r.run << ',' << r.frame << ',' << r.offset << ',' << r.video << ',' << r.end
		    << ',' << r.at << ',' << r.state << ',' << r.value << ',' << r.map << ',' << dt(r.ready, r.captured)
		    << ',' << dt(r.sent, r.captured) << ',' << dt(r.evaluated, r.sent) << ',' << dt(r.finished, r.sent)
		    << ',' << dt(r.received, r.sent) << ',' << dt(r.shown, r.captured) << ',' << r.js << ','
		    << r.displayed << '\n';
	}
}
bool attach(Channel &ch, obs_source_t *input, bool collect = false)
{
	ch.probe = true;
	ch.history.reserve(512);
	if (!ch.start((dir / "mask-worker.exe").wstring())) {
		blog(LOG_ERROR, "ACT FAIL worker startup %lu", ch.failure ? ch.failure : GetLastError());
		return false;
	}
	Sleep(100);
	graphics([&] {
		game->channel = &ch;
		game->present = collect ? observe : nullptr;
		setInput(input);
	});
	return true;
}
void disconnect(obs_source_t *input)
{
	setInput(input, false);
	game->channel = nullptr;
	game->present = nullptr;
}
void scenario(std::ostream &out, obs_source_t *input, obs_source_t *other, const std::string &name, Fault fault)
{
	Channel ch;
	bool change = name == "switch" || name == "stop" || name == "remove";
	if (!attach(ch, name == "remove" ? other : input))
		return;
	Sleep(240);
	auto lag = obs_get_lagged_frames();
	uint64_t id = 0, generation = 0;
	graphics([&] {
		check(ch.applied > 0 && game->visible, "startup");
		generation = game->generation;
		id = game->tick;
		if (!game->previous || !game->previous->update)
			++id;
		ch.next = fault;
	});
	// Graphics tasks run after a video update. Pin the old response until the switch.
	for (int attempt = 0; attempt < 4; ++attempt) {
		bool reached = false;
		Sleep(2);
		graphics([&] {
			if (game->tick <= id)
				return;
			reached = true;
			check(ch.pending == id && ch.active == fault, "request in flight");
			if (name == "consecutive")
				ch.next = Fault::Late3;
			if (change) {
				if (name == "remove")
					obs_source_remove(other);
				else
					setInput(name == "switch" ? other : input, name == "switch");
				ch.active = Fault::None;
				SetEvent(ch.gate.h);
			}
		});
		if (reached)
			break;
	}
	if (change && name != "switch") {
		Sleep(120);
		graphics([&] {
			check(!game->input && !game->visible && !game->reduced && ch.pending == id, "inactive");
			setInput(input);
		});
	}
	Sleep(320);
	bool halt = fault != Fault::Late3 && !change;
	graphics([&] {
		auto r = ch.find(id);
		std::string expected = change                  ? "stale"
				       : fault == Fault::Late3 ? "shown"
				       : fault == Fault::Late4 ? "expired"
				       : fault == Fault::Exit  ? "exit"
							       : "timeout";
		bool ok = r && r->end == expected && r->run == generation && r->sent &&
			  ((r->shown != 0) == (fault == Fault::Late3));
		if (ok && !change && fault != Fault::Exit)
			ok = r->at - id == (fault == Fault::Late3 ? 3 : 4);
		if (halt)
			ok = ok && ch.halted && !game->visible && !game->input && !game->reduced;
		else
			ok = ok && !ch.halted && game->visible && game->visible->frame > id &&
			     ch.appliedRun == game->generation &&
			     (change ? game->generation > generation : game->generation == generation) &&
			     OBSGetStrongRef(game->input) == (name == "switch" ? other : input);
		blog(LOG_INFO, "ACT case %s id=%llu end=%s at=%llu lag=%u", name.c_str(), id, r ? r->end : "missing",
		     r ? r->at : 0, obs_get_lagged_frames() - lag);
		if (fault == Fault::Late3) {
			auto mid = ch.find(id + 1), next = ch.find(id + 2);
			bool thirty = game->video.fps_num == 30 * game->video.fps_den;
			ok = ok && mid && next && r && std::string(mid->end) == (thirty ? "busy" : "intermediate") &&
			     next->state == r->state + 1 && next->shown;
		}
		if (fault == Fault::Late3) {
			unsigned gaps = 0, held = 0;
			for (auto &row : ch.history) {
				if (row.frame < id || row.frame > id + 5)
					continue;
				if (!row.displayed)
					++gaps;
				if (row.displayed == id)
					++held;
			}
			auto next = ch.find(id + 2);
			blog(LOG_INFO, "ACT continuity %s gaps=%u held=%u", name.c_str(), gaps, held);
			ok = ok && gaps == 0 && next && next->at == id + (name == "consecutive" ? 5 : 4) &&
			     held == (name == "consecutive" ? 2 : 1);
		}
		check(ok && !game->invalid, name.c_str());
		disconnect(input);
	});
	saveTrace(out, name, ch);
	if (halt) {
		check(ch.packet->replyFrame == id && ch.packet->counter == ch.applied + 1, "unapplied update");
		Channel fresh;
		if (!attach(fresh, input))
			return;
		Sleep(240);
		graphics([&] {
			check(game->visible && game->generation > generation && fresh.applied > 0 &&
				      fresh.history.front().state == 1,
			      "restart");
			disconnect(input);
		});
		saveTrace(out, name + "-restart", fresh);
	}
}
unsigned probeStride(const obs_video_info &video){
 if(!video.fps_den)return 0;
 if(video.fps_num==30ULL*video.fps_den)return 1;
 if(video.fps_num==60ULL*video.fps_den)return 2;
 return 0;
}
void extended(obs_source_t *input)
{
	graphics([&] {
		fixture->w = 540;
		fixture->h = 960;
		fixture->x = 125;
		fixture->moving = false;
		setInput(input);
	});
	Sleep(300);
	graphics([&] {
		snapshot("portrait");
		setInput(input, false);
check(probeStride(game->video)==0,"inactive frame rate");
		fixture->w = 1280;
		fixture->h = 720;
	});
	sweep.create();
	if (!sweep.texture) {
		check(false, "texture");
		return;
	}
	blog(LOG_INFO, "ACT grid %u x %u", cols, rows);
	std::ofstream out(dir / "trace.csv");
	out << "case,run,frame,offset,video_ns,end,at,state,value,map_ms,mask_ms,send_ms,eval_ms,finish_ms,receive_ms,display_ms,js_ms,displayed\n";
	Channel ch;
	graphics([] {
		sweeping = true;
		sweep.offset = -1;
	});
	if (attach(ch, input, true)) {
		Sleep(200);
		for (int i = 0; i < Sweep::steps; ++i) {
			graphics([&] { sweep.offset = i; });
			Sleep(45);
		}
		graphics([] {
			sweep.origin = 0;
			sweep.moving = true;
		});
		measure("precision");
		graphics([&] {
			unsigned stride=probeStride(game->video);
 if(!stride)blog(LOG_ERROR,"ACT FAIL inactive during precision halted=%d frames=%zu",int(ch.halted),ch.history.size());
			bool ok = stride == 1 || stride == 2;
			unsigned shown = 0;
			for (size_t i = 0; ok && i < ch.history.size(); ++i) {
				auto &r = ch.history[i];
				if (i % stride != 0)
					ok = std::string(r.end) == "intermediate" && !r.sent;
				else if (i + 2 < ch.history.size())
					ok = r.shown && r.state == ++shown && r.at == r.frame + 2;
				else
					ok = !r.shown;
			}
			blog(LOG_INFO, "ACT fixed frames=%zu updates=%u stride=%u", ch.history.size(), shown, stride);
			check(ok && !game->invalid && game->visible && shown == ch.applied &&
				      shown == sweep.seen.size(),
			      "worker matched");
			disconnect(input);
			sweep.moving = false;
			sweep.offset = 0;
		});
		saveTrace(out, "normal", ch);
	}
	auto other = obs_source_create("act_fixture", "Alternate", nullptr, nullptr);
	scenario(out, input, other, "late3", Fault::Late3);
	scenario(out, input, other, "consecutive", Fault::Late3);
	scenario(out, input, other, "late4", Fault::Late4);
	scenario(out, input, other, "silent", Fault::Silent);
	scenario(out, input, other, "exit", Fault::Exit);
	scenario(out, input, other, "stop", Fault::Late4);
	if (other) {
		scenario(out, input, other, "switch", Fault::Late4);
		scenario(out, input, other, "remove", Fault::Late4);
		obs_source_release(other);
	} else
		check(false, "alternate");
	graphics([] { sweeping = false; });
	sweep.release();
	std::ofstream grid(dir / "sweep.csv");
	check(sweep.finish(grid) && out.good(), "grid accuracy");
	sweep.seen.clear();
}
