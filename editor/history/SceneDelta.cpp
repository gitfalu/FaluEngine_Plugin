#include "SceneDelta.h"
#include <set>
#include <unordered_map>

using json = nlohmann::json;

namespace Editor
{
	namespace
	{
		constexpr size_t kSparseThreshold = 64;

		std::optional<json> some(const json& value)
		{
			return std::optional<json>(std::in_place, value);
		}

		void diffValue(const json::json_pointer& path, const json& a, const json& b, std::vector<Change>& out)
		{
			if (a == b) return;

			if (a.is_object() && b.is_object())
			{
				for (const auto& [key, value] : a.items())
				{
					if (b.contains(key)) diffValue(path / key, value, b.at(key), out);
					else out.push_back({ path / key,some(value),std::nullopt,{} });
				}
				for (const auto& [key, value] : b.items())
					if (!a.contains(key)) out.push_back({ path / key,std::nullopt,some(value),{} });

				return;
			}

			if (a.is_array() && b.is_array() && a.size() == b.size() && a.size() >= kSparseThreshold)
			{
				Change change{ path,some(json::array()),some(json::array()),{} };
				for (size_t i = 0; i < a.size(); ++i)
				{
					if (a[i] == b[i]) continue;
					change.indices.push_back(static_cast<uint32_t>(i));
					change.before->push_back(a[i]);
					change.after->push_back(b[i]);
				}

				if (change.indices.size() < a.size() / 2)
				{
					out.push_back(std::move(change));
					return;
				}
			}

			out.push_back({ path,some(a),some(b),{} });
		}

		std::vector<std::string> tokens(json::json_pointer path)
		{
			std::vector<std::string> result;
			while (!path.empty())
			{
				result.insert(result.begin(), path.back());
				path.pop_back();
			}
			return result;
		}

		std::string entityName(const json& state, const std::string& uuid)
		{
			const auto entities = state.find("entities");
			if (entities == state.end() || !entities->contains(uuid)) return {};
			return entities->at(uuid).value("name", std::string{});
		}
	}


	json toKeyedState(const json& sceneRoot)
	{
		const json raw = { { "raw",sceneRoot} };
		if (!sceneRoot.contains("entities")) return raw;

		std::unordered_map<uint32_t, std::string> keys;
		std::set<std::string> used;
		for (const auto& e : sceneRoot.at("entities"))
		{
			if (!e.contains("uuid") || !e.contains("id")) return raw;
			const std::string key = std::to_string(e.at("uuid").get<uint64_t>());
			if (!used.insert(key).second) return raw;
			keys[e.at("id").get<uint32_t>()] = key;
		}

		json state = { { "meta",sceneRoot}, {"order",json::array()},{"entities",json::object()} };
		state["meta"].erase("entities");

		for (const auto& source : sceneRoot.at("entities"))
		{
			json e = source;
			const std::string key = keys[e.at("id").get<uint32_t>()];
			e.erase("id");
			if (e.contains("parent"))
			{
				const auto parent = keys.find(e.at("parent").get<uint32_t>());
				if (parent == keys.end()) return raw;
				e["parent"] = parent->second;
			}

			state["order"].push_back(key);
			state["entities"][key] = std::move(e);
		}
		return state;
	}

	json toSceneJson(const json& state)
	{
		if (state.contains("raw")) return state.at("raw");

		std::unordered_map<std::string, uint32_t> ids;
		uint32_t next = 0;
		for (const auto& key : state.at("order")) ids[key.get<std::string>()] = next++;

		json root = state.at("meta");
		root["entities"] = json::array();
		for (const auto& key : state.at("order"))
		{
			const std::string uuid = key.get<std::string>();
			json e = state.at("entities").at(uuid);
			e["id"] = ids[uuid];
			if (e.contains("parent")) e["parent"] = ids.at(e.at("parent").get<std::string>());
			root["entities"].push_back(std::move(e));
		}
		return root;
	}

	std::vector<Change> diffState(const json& before, const json& after)
	{
		std::vector<Change> changes;
		diffValue(json::json_pointer{}, before, after, changes);
		return changes;
	}

	void applyChanges(nlohmann::json& state, const std::vector<Change>& changes, bool forward)
	{
		for (const auto& change : changes)
		{
			const auto& value = forward ? change.after : change.before;
			if (!change.indices.empty())
			{
				json& array = state.at(change.path);
				for (size_t i = 0; i < change.indices.size(); ++i)
					array.at(change.indices[i]) = value->at(i);
			}
			else if (value) state[change.path] = *value;
			else state.at(change.path.parent_pointer()).erase(change.path.back());
		}
	}

	ChangeSummary summarize(const nlohmann::json& before, const nlohmann::json& after, const std::vector<Change>& changes)
	{
		using Action = ChangeSummary::Action;
		ChangeSummary result;
		result.action = Action::Reordered;
		bool found = false;
		std::set<std::string> targets;

		for (const auto& change : changes)
		{
			const auto t = tokens(change.path);
			if (t.size() < 2 || t[0] != "entities") continue;
			targets.insert(t[1]);

			Action action = Action::Modified;
			std::string field;
			if (t.size() == 2) action = change.before ? Action::Removed : Action::Added;
			else if (t[2] == "parent") action = Action::Reparented;
			else if (t[2] == "name") action = Action::Renamed;
			else field = t.size() > 3 ? t[2] + "." + t[3] : t[2];

			if (!found || action < result.action)
			{
				found = true;
				result.action = action;
				result.field = field;
				result.target = entityName(after, t[1]);
				if (result.target.empty()) result.target = entityName(before, t[1]);
			}
		}

		if (!targets.empty()) result.others = static_cast<int>(targets.size()) - 1;
		return result;
	}

	size_t estimateBytes(const std::vector<Change>& changes)
	{
		size_t bytes = 0;
		for (const auto& c : changes)
		{
			bytes += c.path.to_string().size() + c.indices.size() * sizeof(uint32_t);
			if (c.before) bytes += c.before->dump().size();
			if (c.after) bytes += c.after->dump().size();
		}
		return bytes;
	}

}
