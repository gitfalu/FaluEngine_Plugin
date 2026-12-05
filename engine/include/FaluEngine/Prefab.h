/*****************************************************************//**
 * \file   Prefab.h
 * \brief  親子階層を応用したプレハブのデータ構造と付随されるエンティティ処理
 * 
 * \author tsunn
 * \date   December 2026
 *********************************************************************/
#pragma once
#include <FaluEngine/EngineExport.h>
#include <FaluEngine/Prop.h>
#include <entt/entt.hpp>
#include <string>
#include <vector>

namespace FaluEngine
{
	class Scene; class Entity;

	/// @brief Prefabから生成された階層のルートに付く
	struct PrefabInstanceComponent
	{
		FALU_PROP(std::string, prefabPath, std::string(), FieldAttr::Hidden());
	};

	class FALU_SCENE_API Prefab
	{
	public:
		static constexpr const char* kExtension = ".prefab";
		static constexpr const char* kDirectory = "assets/prefabs";

		/// @brief Root以下をPrefabとして保存を行う。
		/// @param scene アクティブシーン
		/// @param root 保存元エンティティ
		/// @param assetPath 保存先ディレクトリ
		/// @return 
		static bool createFromEntity(Scene& scene, Entity root, const std::string& assetPath);

		/// @brief Prefabを階層として生成してルートを返す関数
		/// @param scene 
		/// @param assetPath 
		/// @param parent 
		/// @return 
		static Entity instantiate(Scene& scene, const std::string& assetPath, Entity parent);
		static Entity instantiate(Scene& scene, const std::string& assetPath);


		/// @brief 配置したプレハブのインスタンスの変更をもとのPrefabに適用する
		/// @param scene 
		/// @param instanceRoot 
		/// @return 
		static bool apply(Scene& scene, Entity instanceRoot);

		static Entity revert(Scene& scene, Entity instanceRoot);

		/// @brief Prefabとのリンクを外す
		/// @param scene 
		/// @param instanceRoot 
		static void unpack(Scene& scene, Entity instanceRoot);

		/// @brief 同じPrefabのほかのインスタンスに最新の状態を適用する
		/// @param scene 
		/// @param assetPath 
		/// @param except 
		/// @return 
		static int refreshInstances(Scene& scene, const std::string& assetPath, entt::entity except = entt::null);

		[[nodiscard]] static bool isInstanceRoot(Entity e);
		[[nodiscard]] static std::string getPath(Entity e);

		/// @brief 指定したエンティティまたはその祖先でPrefabInstanceを持つものを探す
		/// @param e 
		/// @return 
		[[nodiscard]] static Entity findOwningRoot(Entity e);

		/// @brief 名前から未使用の保存先パスを作成
		/// @param name 
		/// @return 
		[[nodiscard]] static std::string makeUniqueAssetPath(const std::string& name);

		/// @brief assets/prefabsの下にあるPrefab一覧
		/// @return 
		[[nodiscard]] static std::vector<std::string> listPrefabs();
	};
}
