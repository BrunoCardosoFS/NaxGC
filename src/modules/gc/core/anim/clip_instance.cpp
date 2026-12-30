/*
NaxTV
Copyright (C) 2026 Bruno Cardoso <brunocardosofs@gmail.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "modules/gc/core/anim/clip_instance.hpp"

#include <algorithm>
#include <cmath>

namespace naxtv::gc {

ClipInstance::ClipInstance(uint64_t id, const ClipDef &def, const Scene &scene, double start_time, double speed,
			   TriggerMode mode, std::optional<uint64_t> parent_id, std::string_view queue_name)
	: id_(id),
	  clip_def_(&def),
	  local_time_(start_time),
	  speed_(speed),
	  mode_(mode),
	  parent_id_(parent_id),
	  queue_name_(queue_name)
{
	track_states_.reserve(clip_def_->tracks.size());
	for (std::size_t i = 0; i < clip_def_->tracks.size(); ++i) {
		track_states_.push_back(ActiveTrackState::init(i, clip_def_->tracks[i], scene));
	}

	fired_triggers_.assign(clip_def_->triggers.size(), 0);

	if (clip_def_->duration.has_value()) {
		own_duration_ = *clip_def_->duration;
	} else {
		double max_dur = 0.0;
		for (const auto &ts : track_states_) {
			max_dur = std::max(max_dur, ts.start + ts.duration);
		}
		own_duration_ = max_dur;
	}

	if (!clip_def_->loop && local_time_ >= own_duration_) {
		own_tracks_completed_ = true;
	}
}

void ClipInstance::remove_child(uint64_t child_id)
{
	auto it = std::find(children_ids_.begin(), children_ids_.end(), child_id);
	if (it != children_ids_.end()) {
		children_ids_.erase(it);
	}
}

void ClipInstance::check_triggers(double t_old, double t_new, std::vector<TriggerSpawnRequest> &out_spawns)
{
	for (std::size_t i = 0; i < clip_def_->triggers.size(); ++i) {
		if (fired_triggers_[i] != 0) {
			continue;
		}

		const auto &trig = clip_def_->triggers[i];
		double t_fire = 0.0;

		switch (trig.event_kind) {
		case TriggerEventKind::AtTime:
			t_fire = trig.at + trig.delay;
			break;
		case TriggerEventKind::OnMarker: {
			auto m_it = clip_def_->markers.find(trig.marker_name);
			if (m_it != clip_def_->markers.end()) {
				t_fire = m_it->second + trig.delay;
			} else {
				t_fire = trig.delay;
			}
			break;
		}
		case TriggerEventKind::OnEnd:
			t_fire = own_duration_ + trig.delay;
			break;
		}

		const bool fires = (t_old < 0.0) ? (t_fire <= t_new) : (t_fire > t_old && t_fire <= t_new);

		if (fires) {
			fired_triggers_[i] = 1;
			const double dt_residual = std::max(0.0, t_new - t_fire);
			const double child_speed = trig.inherit_speed ? speed_ : trig.speed;

			out_spawns.push_back(TriggerSpawnRequest{
				trig.play,
				dt_residual,
				child_speed,
				trig.mode,
				id_,
				(trig.mode == TriggerMode::Linked) ? queue_name_ : std::string_view{},
			});
		}
	}
}

void ClipInstance::check_initial_triggers(std::vector<TriggerSpawnRequest> &out_spawns)
{
	check_triggers(-1.0, local_time_, out_spawns);
}

void ClipInstance::advance(double dt, std::vector<TriggerSpawnRequest> &out_spawns)
{
	if (is_stopped_) {
		return;
	}

	const double t_old = local_time_;
	local_time_ += dt * speed_;
	const double t_new = local_time_;

	check_triggers(t_old, t_new, out_spawns);

	if (clip_def_->loop && clip_def_->duration.has_value() && *clip_def_->duration > 0.0) {
		const double dur = *clip_def_->duration;
		if (local_time_ >= dur) {
			local_time_ = std::fmod(local_time_, dur);
			// Reset triggers so they can fire in future loops (including at == 0)
			std::fill(fired_triggers_.begin(), fired_triggers_.end(), 0);
			check_triggers(-1.0, local_time_, out_spawns);
		}
	} else {
		if (local_time_ >= own_duration_) {
			own_tracks_completed_ = true;
		}
	}
}

void ClipInstance::evaluate_tracks(const Scene &scene)
{
	for (std::size_t i = 0; i < track_states_.size(); ++i) {
		track_states_[i].evaluate(clip_def_->tracks[i], local_time_, scene);
	}
}

} // namespace naxtv::gc
