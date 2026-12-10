#include "Object3d.hlsli"
#include "Common.hlsli"
#include "Lighting.hlsli"
#include "LightCulling.hlsli"
#include "SkyClearing.hlsli"

Texture2D<float4> gTexture : register(t0);
TextureCube<float4> gEnvironmentTexture : register(t1);
Texture2D<float32_t> gMaskTexture : register(t2);
SamplerState gSampler : register(s0);

ConstantBuffer<Material> gMaterial : register(b0);
ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);

struct PixelShaderOutput {
	float4 color : SV_TARGET0;
};

ConstantBuffer<Camera> gCamera : register(b2);
ConstantBuffer<LightCounts> gLightCounts : register(b3);
StructuredBuffer<PointLight> gPointLights : register(t3);
StructuredBuffer<SpotLight> gSpotLights : register(t4);
// マスごとのライトの名簿（LightCulling.hlsli の形）
StructuredBuffer<uint> gTileLights : register(t5);

struct FogData {
    float4 color;        // 霧の色（晴れの円があるときは円の外側の霧の色）
    float nearDist;
    float farDist;
    float enabled;
    float padding;
    float4 clearColor;   // rgb: 円の内側の霧の色
    float4 clearCircle;  // xyz: 晴れの円の中心の向き, w: 半径（ラジアン。0 以下で晴れなし）
    float4 clearEdge;    // x: 境目のぼかしの幅, y: 外側で闇が濃くなる帯の幅, z: 濃くなる強さ, w: 境目をノイズで揺らす幅（ラジアン）
    float skyTime;       // 空の時刻（秒）
};
ConstantBuffer<FogData> gFog : register(b5);

// viewDir の向きに見える霧の色。晴れの円があるときは、その向きが空の円の内側か外側かで決める
// （空と同じ式。外側は淀んだ空の霧の色で、境目のすぐ外側の帯では空と同じだけ暗く、内側は晴れた空の霧の色）
float3 FogColor(float3 viewDir) {
	if (gFog.clearCircle.w <= 0.0f) {
		return gFog.color.rgb;
	}
	float n = SkyCloudNoise(viewDir, gFog.skyTime);
	float outside = ClearCircleOutside(viewDir, gFog.clearCircle, gFog.clearEdge.w, n);
	float clearRatio = ClearCircleRatio(outside, gFog.clearEdge.x);
	float darken = 1.0f - gFog.clearEdge.z * ClearCirclePush(outside, gFog.clearEdge.y);
	return lerp(gFog.color.rgb * darken, gFog.clearColor.rgb, clearRatio);
}

//=========================
// 模様の光と傷
//=========================
static const float kPi = 3.14159265f;
// 傷から伸びる放射状のひびの本数
static const int kCrackCount = 7;
// 穴が開ききるまでに使う、開いた割合の範囲（残りでひびが伸びる）
static const float kHoleOpenPart = 0.3f;
// ひびが伸び始める、開いた割合
static const float kCrackStartOpen = 0.15f;
// ひびの暗い壁の明るさ（面の色に掛ける）
static const float kCrackWallDarkness = 0.1f;
// ひびの中の光る線の太さ（ひびの太さに対する割合）
static const float kCrackCorePart = 0.3f;
// 縁の欠けた殻の明るさ（面の色に掛ける）
static const float kRimDarkness = 0.15f;
// 縁のうち中の光を受けて光る、穴に接する部分の幅（縁の幅に対する割合）
static const float kRimLipPart = 0.25f;
// 縁の光る部分の明るさ（穴の光に対する割合）
static const float kRimLipLight = 0.8f;
// 穴の縁での光の明るさ（中心を 1 としたときの割合）
static const float kHoleEdgeLight = 0.3f;
// 穴の中のくぼみの明るさ（面の色に掛ける。縁のすぐ内側と中心）
static const float kHoleCavityEdge = 0.2f;
static const float kHoleCavityCenter = 0.05f;
// 穴の中心の白く飛ぶ点の絞り（大きいほど小さな点になる）
static const float kHoleWhitePower = 8.0f;
// 傷を描く面の向き：面の向きと傷の外向きの内積がこの範囲で、薄い→そのまま描く（0.5 ≒ 60 度）
static const float kWoundFacingFadeLow = 0.4f;
static const float kWoundFacingFadeHigh = 0.6f;
// 傷の計算で使う判定・波・ひびの調整値
static const float kWoundMaxHeightScale = 0.6f;    // ひび長さに対する法線方向の打ち切り倍率
static const float kWoundMaxRadiusScale = 1.5f;    // ひび長さに対する半径の打ち切り倍率
static const int kWoundJagWaveCount = 3;           // 穴の縁をぎざぎざにする波の数
static const float3 kWoundJagWaves[kWoundJagWaveCount] = { // 穴の縁をぎざぎざにする波（振幅, 周波数, 位相）
	float3(0.55f, 3.0f, 1.3f),
	float3(0.3f, 7.0f, 0.4f),
	float3(0.15f, 13.0f, 2.1f),
};
static const float kWoundRimBaseRatio = 0.7f;      // 殻の幅の基準割合
static const float3 kWoundRimWave = float3(0.3f, 5.0f, 0.8f); // 殻の幅の揺れ（振幅, 周波数, 位相）
static const float kWoundSeedOffset = 10.0f;       // 乱数の種をずらす基本幅
static const float kWoundAngleJitter = 0.7f;       // ひびの基本角度の乱数振れ幅（1本あたり）
static const float kWoundMinCrackScale = 1.8f;     // ひびの最短長さ（穴半径の倍率）
static const float kWoundBendRatio1 = 0.35f;       // 1つ目の折れ点の進行割合
static const float kWoundBendRatio2 = 0.7f;        // 2つ目の折れ点の進行割合
static const float kWoundCrackStartScale = 0.8f;   // ひび開始位置（穴半径の倍率）
static const float kWoundBendAngleJitter = 0.5f;   // 折れ点1・2の角度揺らぎ幅
static const float kWoundTipAngleJitter = 0.6f;    // 先端の角度揺らぎ幅
static const float kWoundBranchMinAngle = 0.5f;    // 枝が分かれる最小角度（ラジアン）
static const float kWoundBranchAngleJitter = 0.4f; // 枝角度の追加揺らぎ幅
static const float kWoundBranchLengthRatio = 0.45f; // 残り長さに対する枝の長さの割合
static const float kWoundWidthTaper = 0.8f;        // 先端に向かって細くなる指数
static const float kWoundBranchWidthRatio = 0.6f;  // 本線に対する枝の太さ割合
static const float kWoundWallSoftRatio = 0.6f;     // ひび壁のぼかし開始割合
static const float kWoundCoreSoftRatio = 0.4f;     // ひび光線のぼかし開始割合
static const float kWoundLightFalloff = 1.5f;      // ひび先の光の減衰指数
static const float kWoundSpillFalloff = 2.0f;      // 穴の周囲へのにじみ光の減衰倍率
static const float kMinWoundLength = 1e-5f;        // 傷の距離正規化で0除算を防ぐ微小値
static const float kMinSegmentLengthSq = 1e-8f;    // 線分距離の0除算を防ぐ微小値

// 確認用表示モード（C++ 側の debugView の番号の並びと同じ）
static const int kDebugViewBaseColor = 1;    // ベースカラーのみ
static const int kDebugViewNormal = 2;       // 法線
static const int kDebugViewFacing = 3;       // 表面/裏面
static const int kDebugViewWhiteTex = 4;     // テクスチャを白に置き換えてライティング確認
static const int kDebugViewBrokenNormal = 5; // 壊れた法線の検出
static const int kDebugViewTileHeat = 6;     // タイルごとのライト数ヒートマップ

// 通常・Unlit・ディゾルブ・フォグの調整値
static const float kAlphaCutoff = 0.5f;            // アルファテストのしきい値
static const float kMinDissolveEdgeRange = 1e-4f;  // 球ディゾルブ縁幅の最小値
static const float kLaserCorePower = 3.0f;         // Unlit中心コアの絞り指数
static const float3 kLaserCoreBrightness = float3(2.5f, 2.5f, 2.5f); // Unlit中心コアの輝度
static const float kLaserAuraPower = 0.8f;         // Unlit外側オーラの指数
static const float kLaserAuraBase = 0.4f;          // Unlit外側オーラの最低明るさ
static const float kMinRimPower = 0.01f;           // リムライト指数の最小値
static const float3 kDebugFrontColor = float3(0.0f, 0.6f, 0.0f); // 表向きの確認色
static const float3 kDebugBackColor = float3(1.0f, 0.0f, 0.0f);  // 裏向きの確認色
static const float kMinNormalLengthSq = 1e-8f;     // 法線長チェックの0判定しきい値
static const float kMinFogDirectionLength = 1e-4f; // フォグ視線正規化の0除算を防ぐ微小値

//=========================
// マスごとのライトの数の表示（debugView 6）
//=========================
// この数以上は赤で塗る
static const uint kTileHeatMax = 32;
// マスの境目の画素に掛ける明るさ
static const float kTileBorderBrightness = 0.6f;

// ライトの数を色にする。0 は黒、1 から上は 青 → 緑 → 黄 → 赤
float3 TileHeatColor(uint count) {
	if (count == 0) {
		return float3(0.0f, 0.0f, 0.0f);
	}
	float t = saturate(float(count - 1) / float(kTileHeatMax - 1)) * 3.0f;
	if (t < 1.0f) {
		return lerp(float3(0.0f, 0.0f, 1.0f), float3(0.0f, 1.0f, 0.0f), t);
	}
	if (t < 2.0f) {
		return lerp(float3(0.0f, 1.0f, 0.0f), float3(1.0f, 1.0f, 0.0f), t - 1.0f);
	}
	return lerp(float3(1.0f, 1.0f, 0.0f), float3(1.0f, 0.0f, 0.0f), t - 2.0f);
}

// 0〜1 の決まった乱数（同じ n なら同じ値）
float Hash11(float n) {
	return frac(sin(n * 127.1f) * 43758.5453f);
}

// 向き angle（ラジアン）の単位ベクトル
float2 AngleToDir(float angle) {
	return float2(cos(angle), sin(angle));
}

// 点 p から線分 ab までの距離
float SegmentDistance(float2 p, float2 a, float2 b) {
	float2 ab = b - a;
	float h = saturate(dot(p - a, ab) / max(dot(ab, ab), kMinSegmentLengthSq));
	return length(p - a - ab * h);
}

// テクスチャの水色の所だけを光らせる。水色らしさ＝min(緑, 青) − 赤（灰色・白は 0 に近い）
float3 ApplyPatternGlow(float3 color, float3 textureRgb) {
	float cyan = min(textureRgb.g, textureRgb.b) - textureRgb.r;
	float pattern = smoothstep(gMaterial.patternRange.x, gMaterial.patternRange.y, cyan);
	return color + gMaterial.patternGlow.rgb * gMaterial.patternGlow.w * pattern;
}

// 傷：傷の面（中心・外向き・面に沿った向き）に画素を投げ、中心からの距離と向きで、穴・縁の欠けた殻・ひびを描く
float3 ApplyWound(float3 color, float3 worldPosition, float3 surfaceNormal) {
	float radius = gMaterial.woundCenter.w;
	float crackLength = gMaterial.woundNormal.w;
	float open = gMaterial.woundTangent.w;
	float crackWidth = gMaterial.woundShape.x;
	float rimWidth = gMaterial.woundShape.y;
	float rimJag = gMaterial.woundShape.z;
	float spill = gMaterial.woundShape.w;
	float3 glowLight = gMaterial.woundGlow.rgb * gMaterial.woundGlow.w;

	float3 n = gMaterial.woundNormal.xyz;
	float3 t = gMaterial.woundTangent.xyz;
	float3 b = cross(n, t);
	float3 d = worldPosition - gMaterial.woundCenter.xyz;

	// 傷の面から離れた所・傷の外向きと違う向きの面（体の反対側など）には描かない
	float height = dot(d, n);
	float facing = smoothstep(kWoundFacingFadeLow, kWoundFacingFadeHigh, dot(surfaceNormal, n));
	if (abs(height) > crackLength * kWoundMaxHeightScale || facing <= 0.0f) {
		return color;
	}
	float3 baseColor = color;
	float2 q = float2(dot(d, t), dot(d, b));
	float r = length(q);
	if (r > crackLength * kWoundMaxRadiusScale) {
		return color;
	}
	float angle = atan2(q.y, q.x);

	// 開いた割合を、穴が開く分とひびが伸びる分に分ける
	float holeOpen = saturate(open / kHoleOpenPart);
	float crackOpen = saturate((open - kCrackStartOpen) / (1.0f - kCrackStartOpen));

	// 穴の縁は、角度で半径を揺らしてぎざぎざにする（周期の違う sin を重ねる。-1〜1）
	float jag = 0.0f;
	[unroll]
	for (int w = 0; w < kWoundJagWaveCount; ++w) {
		jag += kWoundJagWaves[w].x * sin(kWoundJagWaves[w].y * angle + kWoundJagWaves[w].z);
	}
	float holeRadius = radius * holeOpen * (1.0f + rimJag * jag);
	// 欠けてめくれた殻の外側の縁（場所によって幅が違う）
	float rimOuter = holeRadius * (1.0f + rimWidth * (kWoundRimBaseRatio + kWoundRimWave.x * sin(kWoundRimWave.y * angle + kWoundRimWave.z)));

	//---- ひび：中心から外へ 3 つの線分で折れ曲がりながら伸び、途中から短い枝が 1 本分かれる ----
	float crack = 0.0f;     // ひびの中か（0〜1）
	float crackLight = 0.0f; // ひびの中の光（根元ほど強い）
	for (int k = 0; k < kCrackCount; ++k) {
		float seed = float(k) + 1.0f;
		float baseAngle = (float(k) + kWoundAngleJitter * Hash11(seed)) * (2.0f * kPi / float(kCrackCount));
		float crackEnd = lerp(radius * kWoundMinCrackScale, crackLength, Hash11(seed + kWoundSeedOffset));
		// 折れ点の半径と向き
		float r1 = lerp(radius, crackEnd, kWoundBendRatio1);
		float r2 = lerp(radius, crackEnd, kWoundBendRatio2);
		float2 p0 = AngleToDir(baseAngle) * radius * kWoundCrackStartScale;
		float2 p1 = AngleToDir(baseAngle + (Hash11(seed + kWoundSeedOffset * 2.0f) - 0.5f) * kWoundBendAngleJitter) * r1;
		float2 p2 = AngleToDir(baseAngle + (Hash11(seed + kWoundSeedOffset * 3.0f) - 0.5f) * kWoundBendAngleJitter) * r2;
		float2 p3 = AngleToDir(baseAngle + (Hash11(seed + kWoundSeedOffset * 4.0f) - 0.5f) * kWoundTipAngleJitter) * crackEnd;
		float dist = min(SegmentDistance(q, p0, p1), min(SegmentDistance(q, p1, p2), SegmentDistance(q, p2, p3)));

		// 枝：1 つ目の折れ点から、左右どちらかへ斜めに
		float branchSide = Hash11(seed + kWoundSeedOffset * 5.0f) < 0.5f ? -1.0f : 1.0f;
		float branchAngle = atan2(p1.y, p1.x) + branchSide * (kWoundBranchMinAngle + kWoundBranchAngleJitter * Hash11(seed + kWoundSeedOffset * 6.0f));
		float2 branchEnd = p1 + AngleToDir(branchAngle) * (crackEnd - r1) * kWoundBranchLengthRatio;
		float branchDist = SegmentDistance(q, p1, branchEnd);

		// 根元（穴の縁）から先へ行くほど細くなり、先で尖って消える
		float along = saturate((r - radius) / max(crackEnd - radius, kMinWoundLength));
		float width = crackWidth * pow(1.0f - along, kWoundWidthTaper);
		float branchWidth = width * kWoundBranchWidthRatio;
		// 開いた割合に合わせて、穴の縁から先へ伸びる
		float reach = lerp(radius, crackEnd, crackOpen);
		float visible = step(r, reach) * holeOpen;

		// 暗い壁はひびの太さいっぱい、光る線はその真ん中の細い所だけ
		float mainWall = (1.0f - smoothstep(width * kWoundWallSoftRatio, width, dist)) * visible;
		float branchWall = (1.0f - smoothstep(branchWidth * kWoundWallSoftRatio, branchWidth, branchDist)) * visible;
		float mainCore = (1.0f - smoothstep(width * kCrackCorePart * kWoundCoreSoftRatio, width * kCrackCorePart, dist)) * visible;
		float branchCore = (1.0f - smoothstep(branchWidth * kCrackCorePart * kWoundCoreSoftRatio, branchWidth * kCrackCorePart, branchDist)) * visible;
		crack = max(crack, max(mainWall, branchWall));
		crackLight = max(crackLight, max(mainCore, branchCore) * pow(1.0f - along, kWoundLightFalloff));
	}

	//---- 穴の周りの面ににじむ光（縁から離れるほど弱い） ----
	float outside = max(r - holeRadius, 0.0f);
	float3 lit = color + glowLight * spill * exp(-outside / max(radius, kMinWoundLength) * kWoundSpillFalloff) * holeOpen;

	//---- ひび：暗い壁と、真ん中の細い光 ----
	float crackDarkness = lerp(1.0f, kCrackWallDarkness, crack);
	float3 crackGlow = glowLight * crackLight;
	color = lit * crackDarkness + crackGlow;

	//---- 縁：欠けてめくれた殻は暗く、穴に接する細い所だけ中の光を受ける。ひびと重なる所は暗いほうの暗さにする ----
	if (r >= holeRadius && r < rimOuter) {
		float ring = (r - holeRadius) / max(rimOuter - holeRadius, kMinWoundLength);
		float lip = 1.0f - saturate(ring / kRimLipPart);
		color = lit * min(kRimDarkness, crackDarkness) + crackGlow + glowLight * kRimLipLight * lip * lip;
	}

	//---- 穴：中心へ暗くなるくぼみに光が満ち、縁から中心へ明るくなる。中心の小さな点だけ白く飛ぶ ----
	if (r < holeRadius) {
		float core = 1.0f - r / max(holeRadius, kMinWoundLength);
		float3 cavity = lit * lerp(kHoleCavityEdge, kHoleCavityCenter, core);
		float whiteCore = pow(core, kHoleWhitePower) * gMaterial.woundGlow.w;
		color = cavity + glowLight * lerp(kHoleEdgeLight, 1.0f, core * core) + whiteCore.xxx;
	}
	// 向きが外れていく面ほど、もとの色に戻す
	return lerp(baseColor, color, facing);
}

PixelShaderOutput main(
GeometryShaderOutput input) {
	
	//=========================
    // UV transform & sampling
    //=========================
	float4 transformedUV = mul(float4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
	float4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);
	
	//アルファテスト
	if (textureColor.a <= kAlphaCutoff) {
		discard;
	}

	// ディゾルブ
	float edge = 0.0f;
	if (gMaterial.enableDissolve == kDissolveSphere) {
		// 点からの距離で消す: 「距離 − 半径」が 0 より小さい画素を捨て、0〜dissolveEdgeRange を境目として光らせる
		// 境目は模様の画像で ±dissolveNoise/2 ずらす
		float mask = gMaskTexture.Sample(gSampler, input.texcoord + gMaterial.maskTransform).r;
		float beyond = length(input.worldPosition - gMaterial.dissolveSphere.xyz) - gMaterial.dissolveSphere.w;
		beyond += (mask - 0.5f) * gMaterial.dissolveNoise;
		if (beyond < 0.0f) {
			discard;
		}
		edge = 1.0f - smoothstep(0.0f, max(gMaterial.dissolveEdgeRange, kMinDissolveEdgeRange), beyond);
	} else if (gMaterial.enableDissolve != 0) {
		float mask = gMaskTexture.Sample(gSampler, input.texcoord + gMaterial.maskTransform).r;
		if (mask <= gMaterial.dissolveThreshold) {
			discard;
		}
		// Edgeっぽさを算出
		edge = 1.0f - smoothstep(gMaterial.dissolveThreshold, gMaterial.dissolveThreshold + gMaterial.dissolveEdgeRange, mask);
	}

	//=========================
    // Base color
    //=========================
	float4 base = gMaterial.color * textureColor;
	
	PixelShaderOutput output;
	
    //=========================
    // No lighting (Emissive / Laser)
    //=========================
	if (gMaterial.enableLighting == 0) {
		// 色をそのまま出す（1 を超える色はブルームでにじむ）
		if (gMaterial.flatUnlit > 0.0f) {
			output.color = base;
			return output;
		}

		float3 toEye = normalize(gCamera.worldPosition - input.worldPosition);
		float3 normal = normalize(input.normal);
		// 視線と法線の角度からフレネル係数を計算（中心部ほど大きい）
		float NdotV = saturate(abs(dot(normal, toEye)));

		// 中心コア（純白）と外側（マテリアルカラー）のグラデーション
		float coreFactor = pow(NdotV, kLaserCorePower);
		float3 core = kLaserCoreBrightness * coreFactor;
		float3 aura = base.rgb * (pow(1.0f - NdotV, kLaserAuraPower) + kLaserAuraBase);

		output.color = float4(core + aura, base.a);
		// 縁取り（縁ほど強い、ふちの光の色。強度0なら無効）
		if (gMaterial.rimColor.w > 0.0f) {
			float rim = pow(1.0f - NdotV, max(gMaterial.rimPower, kMinRimPower));
			output.color.rgb += gMaterial.rimColor.rgb * gMaterial.rimColor.w * rim;
		}
		return output;
	}
	
	//=========================
	// Common vectors
	//=========================
	float3 toEye = normalize(gCamera.worldPosition - input.worldPosition);
	float3 normal = normalize(input.normal);

	// 調べるための表示（平行光源の debugView で切り替える）
	if (gDirectionalLight.debugView == kDebugViewBaseColor) {
		output.color = float4(gMaterial.color.rgb * textureColor.rgb, 1.0f);
		return output;
	}
	if (gDirectionalLight.debugView == kDebugViewNormal) {
		output.color = float4(normal * 0.5f + 0.5f, 1.0f);
		return output;
	}
	if (gDirectionalLight.debugView == kDebugViewFacing) {
		output.color = dot(normal, toEye) >= 0.0f ? float4(kDebugFrontColor, 1.0f) : float4(kDebugBackColor, 1.0f);
		return output;
	}
	if (gDirectionalLight.debugView == kDebugViewWhiteTex) {
		textureColor.rgb = float3(1.0f, 1.0f, 1.0f);
	}
	if (gDirectionalLight.debugView == kDebugViewBrokenNormal) {
		// 法線が壊れている画素（NaN・長さ0）はマゼンタ、それ以外は灰色で塗り、捨てずに表示する
		bool brokenNormal = any(isnan(input.normal)) || dot(input.normal, input.normal) < kMinNormalLengthSq;
		output.color = brokenNormal ? float4(1.0f, 0.0f, 1.0f, 1.0f) : float4(0.5f, 0.5f, 0.5f, 1.0f);
		return output;
	}

	// このマスの名簿の先頭（マスごとの名簿を使わないときは読まない）
	uint tileBase = 0;
	if (gLightCounts.useTiles != 0) {
		tileBase = GetTileBase(input.position.xy, gLightCounts.tileCountX);
	}

	if (gDirectionalLight.debugView == kDebugViewTileHeat) {
		// マスに入る点 + スポットの数を色で塗る（マスごとの名簿を使わないときは名簿全体の数）
		uint tileLightCount = gLightCounts.pointLightCount + gLightCounts.spotLightCount;
		if (gLightCounts.useTiles != 0) {
			tileLightCount = gTileLights[tileBase + kTilePointCountOffset] + gTileLights[tileBase + kTileSpotCountOffset];
		}
		float3 heat = TileHeatColor(tileLightCount);
		// マスの左と上の 1 画素を暗くして、マスの形を見えるようにする
		uint2 pixelInTile = uint2(input.position.xy) % kTileSize;
		if (pixelInTile.x == 0 || pixelInTile.y == 0) {
			heat *= kTileBorderBrightness;
		}
		output.color = float4(heat, 1.0f);
		return output;
	}

	float3 baseColor = gMaterial.color.rgb * textureColor.rgb;
		
	//=========================
	// Lighting Calculations
	//=========================
	LightResult dirLight = CalculateDirectionalLight(gDirectionalLight, normal, toEye, gMaterial.shininess, baseColor);
	float3 diffuseSum = dirLight.diffuse;
	float3 specularSum = dirLight.specular;

	// 足すライトの数。マスごとの名簿を使うときはこのマスの数、使わないときは名簿全体の数
	uint pointCount = gLightCounts.pointLightCount;
	uint spotCount = gLightCounts.spotLightCount;
	if (gLightCounts.useTiles != 0) {
		pointCount = gTileLights[tileBase + kTilePointCountOffset];
		spotCount = gTileLights[tileBase + kTileSpotCountOffset];
	}

	// 点の光を足す（マスごとの名簿を使うときは、名簿に書かれた番号のライトを読む）
	for (uint k = 0; k < pointCount; ++k) {
		uint pointIndex = k;
		if (gLightCounts.useTiles != 0) {
			pointIndex = gTileLights[tileBase + kTilePointIndexOffset + k];
		}
		LightResult pointLight = CalculatePointLight(gPointLights[pointIndex], input.worldPosition, normal, toEye, gMaterial.shininess, baseColor);
		diffuseSum += pointLight.diffuse;
		specularSum += pointLight.specular;
	}

	// スポットライトを足す
	for (uint s = 0; s < spotCount; ++s) {
		uint spotIndex = s;
		if (gLightCounts.useTiles != 0) {
			spotIndex = gTileLights[tileBase + kTileSpotIndexOffset + s];
		}
		LightResult spotLight = CalculateSpotLight(gSpotLights[spotIndex], input.worldPosition, normal, toEye, gMaterial.shininess, baseColor);
		diffuseSum += spotLight.diffuse;
		specularSum += spotLight.specular;
	}

	//=========================
	// Output
	//=========================
	output.color.rgb = diffuseSum + specularSum * gMaterial.specularScale;

	// 環境光
	output.color.rgb += CalculateHemisphereAmbient(gDirectionalLight, normal, baseColor);
	
	// Environment Map（係数が0より大きいときだけ読んで足す）
	if (gMaterial.environmentCoefficient > 0.0f) {
		float3 cameraToPosition = normalize(input.worldPosition - gCamera.worldPosition);
		float3 reflectedVector = reflect(cameraToPosition, normalize(input.normal));
		float4 environmentColor = gEnvironmentTexture.Sample(gSampler, reflectedVector);
		output.color.rgb += environmentColor.rgb * gMaterial.environmentCoefficient;
	}

	// Dissolve Edge 発光
	if (gMaterial.enableDissolve != 0) {
		output.color.rgb += edge * gMaterial.dissolveEdgeColor.rgb;
	}

	// Rim Light（縁の発光。強度0なら無効）
	if (gMaterial.rimColor.w > 0.0f) {
		float rim = pow(saturate(1.0f - saturate(dot(normal, toEye))), max(gMaterial.rimPower, kMinRimPower));
		output.color.rgb += gMaterial.rimColor.rgb * gMaterial.rimColor.w * rim;
	}

	// 逆光の縁（平行光源の設定にマテリアルの倍率を掛ける。倍率0なら無効）
	if (gMaterial.backRimScale > 0.0f) {
		output.color.rgb += CalculateBackRim(gDirectionalLight, normal, toEye, gMaterial.backRimScale);
	}

	// 模様の光（強さ0なら無効）
	if (gMaterial.patternGlow.w > 0.0f) {
		output.color.rgb = ApplyPatternGlow(output.color.rgb, textureColor.rgb);
	}

	// 傷（開いた割合0なら無効）
	if (gMaterial.woundTangent.w > 0.0f) {
		output.color.rgb = ApplyWound(output.color.rgb, input.worldPosition, normal);
	}

	// Fog
	if (gFog.enabled != 0.0f) {
		float3 toPixel = input.worldPosition - gCamera.worldPosition;
		float dist = length(toPixel);
		float fogFactor = saturate((dist - gFog.nearDist) / (gFog.farDist - gFog.nearDist));
		float3 fogColor = FogColor(toPixel / max(dist, kMinFogDirectionLength));
		output.color.rgb = lerp(output.color.rgb, fogColor, fogFactor);
	}

	output.color.a = gMaterial.color.a * textureColor.a;
	
	// 計算結果がNaNやInfになったピクセルは描画を破棄する
	if (any(isnan(output.color)) || any(isinf(output.color))) {
		discard;
	}
	
	return output;
}

