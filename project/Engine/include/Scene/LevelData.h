#pragma once
#include <string>
#include <vector>
#include <fstream>
#include <cassert>
// パスは externals への相対パス
#include "../../externals/nlohmann/json.hpp"
#include "Math/Vector3.h"
#include "Math/MathUtil.h"

namespace Engine {

// "レベルデータ" というデータの塊なので個別のオブジェクトとは扱いが違う
struct LevelData {

    struct ColliderData {
        std::string type; // "BOX", "SPHERE" など
        Engine::Vector3 center;
        Engine::Vector3 size;     // BOXの場合
        float radius;     // SPHEREの場合
    };

    // 自キャラの生成データ
    struct PlayerSpawnData {
        // 平行移動
        Engine::Vector3 translation;
        // 回転角
        Engine::Vector3 rotation;
    };

    // 敵キャラの生成データ
    struct EnemySpawnData {
        // ファイル名
        std::string fileName;
        // 平行移動
        Engine::Vector3 translation;
        // 回転角
        Engine::Vector3 rotation;
    };

    struct ObjectData {
        // オブジェクト名
        std::string name;
        // オブジェクト種類 (例: "MESH")
        std::string type;
        // ファイル名 (例: "suzanne.obj")
        std::string fileName;

        // トランスフォーム
        Engine::Vector3 translation;
        Engine::Vector3 rotation;
        Engine::Vector3 scaling;

        // コライダー情報 (オプション)
        bool hasCollider = false;
        ColliderData collider;

        // 子オブジェクトのツリー構造
        std::vector<ObjectData> children;
    };

    // シーン直下のオブジェクトの配列（ツリーのルート要素群）
    std::vector<ObjectData> objects;

    // 自キャラ配列
    std::vector<PlayerSpawnData> players;

    // 敵配列
    std::vector<EnemySpawnData> enemies;

    // Blender の座標（Z が上）の値を、Y が上の座標に入れ替えて読む
    static Engine::Vector3 ReadBlenderVector(const nlohmann::json& value) {
        return { (float)value[0], (float)value[2], (float)value[1] };
    }

    // Blender の回転（度）を、符号を反転し YとZを入れ替えてラジアンで読む
    static Engine::Vector3 ReadBlenderRotation(const nlohmann::json& value) {
        return { Engine::DegToRad(-(float)value[0]), Engine::DegToRad(-(float)value[2]), Engine::DegToRad(-(float)value[1]) };
    }

    // 無効フラグが設定されているか
    static bool IsDisabled(const nlohmann::json& objectJson) {
        return objectJson.contains("disabled") && objectJson["disabled"].get<bool>();
    }

    // 自キャラ・敵キャラの発生ポイントなら players・enemies に足して true を返す（描画オブジェクトには含めない）
    bool TryParseSpawnPoint(nlohmann::json& objectJson) {
        std::string type;
        if (objectJson.contains("type")) {
            type = objectJson["type"].get<std::string>();
        }

        // 自キャラ発生ポイント
        if (type == "PlayerSpawn") {
            if (objectJson.contains("transform")) {
                nlohmann::json& transform = objectJson["transform"];
                PlayerSpawnData spawnData;
                spawnData.translation = ReadBlenderVector(transform["translation"]);
                spawnData.rotation = ReadBlenderRotation(transform["rotation"]);
                players.push_back(spawnData);
            }
            return true;
        }
        // 敵キャラ発生ポイント
        if (type == "EnemySpawn") {
            if (objectJson.contains("transform")) {
                nlohmann::json& transform = objectJson["transform"];
                EnemySpawnData spawnData;
                spawnData.translation = ReadBlenderVector(transform["translation"]);
                spawnData.rotation = ReadBlenderRotation(transform["rotation"]);

                if (objectJson.contains("file_name")) {
                    spawnData.fileName = objectJson["file_name"].get<std::string>();
                }

                enemies.push_back(spawnData);
            }
            return true;
        }
        return false;
    }

    // 再帰的にオブジェクトをパースする関数
    void ParseObjectRecursive(nlohmann::json& jsonObject, ObjectData& objectData) {

        // オブジェクト名
        if (jsonObject.contains("name")) {
            objectData.name = jsonObject["name"].get<std::string>();
        }

        // オブジェクト種類
        if (jsonObject.contains("type")) {
            objectData.type = jsonObject["type"].get<std::string>();
        }

        // ファイル名
        if (jsonObject.contains("file_name")) {
            objectData.fileName = jsonObject["file_name"].get<std::string>();
        }

        // トランスフォームのパラメータ読み込み
        if (jsonObject.contains("transform")) {
            nlohmann::json& transform = jsonObject["transform"];
            objectData.translation = ReadBlenderVector(transform["translation"]);
            objectData.rotation = ReadBlenderRotation(transform["rotation"]);
            objectData.scaling = ReadBlenderVector(transform["scaling"]);
        }

        // コライダーのパラメータ読み込み
        if (jsonObject.contains("collider")) {
            objectData.hasCollider = true;
            nlohmann::json& colliderJson = jsonObject["collider"];
            objectData.collider.type = colliderJson["type"].get<std::string>();

            if (colliderJson.contains("center")) {
                objectData.collider.center = ReadBlenderVector(colliderJson["center"]);
            }
            if (objectData.collider.type == "BOX" && colliderJson.contains("size")) {
                objectData.collider.size = ReadBlenderVector(colliderJson["size"]);
            }
            if (objectData.collider.type == "SPHERE" && colliderJson.contains("radius")) {
                objectData.collider.radius = (float)colliderJson["radius"];
            }
        }

        // 子オブジェクトの再帰パース
        if (jsonObject.contains("children")) {
            nlohmann::json& jsonChildren = jsonObject["children"];
            assert(jsonChildren.is_array());

            for (nlohmann::json& childJson : jsonChildren) {
                // 無効なものと発生ポイントは描画オブジェクトに含めない
                if (IsDisabled(childJson) || TryParseSpawnPoint(childJson)) {
                    continue;
                }

                // 子用のObjectDataを作成してパース
                ObjectData childData;
                ParseObjectRecursive(childJson, childData);
                // パース済みのデータをリストに追加
                objectData.children.push_back(childData);
            }
        }
    }

    // パース関数
    void LoadFile(const std::string& fullpath) {
        std::ifstream file(fullpath);
        if (file.fail()) {
            assert(0);
        }

        nlohmann::json deserialized;
        file >> deserialized;

        assert(deserialized.is_object());
        assert(deserialized.contains("name"));
        assert(deserialized["name"].is_string());

        std::string name = deserialized["name"].get<std::string>();
        assert(name.compare("scene") == 0);

        nlohmann::json& jsonObjects = deserialized["objects"];
        assert(jsonObjects.is_array());

        // シーン直下のオブジェクトから再帰パース開始
        for (nlohmann::json& objectJson : jsonObjects) {
            // 無効なものと発生ポイントは描画オブジェクトに含めない
            if (IsDisabled(objectJson) || TryParseSpawnPoint(objectJson)) {
                continue;
            }

            ObjectData objectData;
            ParseObjectRecursive(objectJson, objectData);
            objects.push_back(objectData);
        }
    }
};

} // namespace Engine