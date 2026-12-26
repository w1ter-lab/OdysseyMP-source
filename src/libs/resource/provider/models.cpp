/*
 * Copyright (c) 2020-2023 The reone project contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "reone/resource/provider/models.h"

#include "reone/system/frameperf.h"
#include "reone/system/renderdiag.h"

#include "reone/graphics/format/mdlmdxreader.h"
#include "reone/graphics/model.h"
#include "reone/graphics/modelnode.h"
#include "reone/graphics/mesh.h"
#include <cstdio>
#include "reone/resource/provider/textures.h"
#include "reone/resource/resources.h"
#include "reone/system/exception/validation.h"
#include "reone/system/logutil.h"
#include "reone/system/stream/memoryinput.h"

using namespace reone::graphics;

namespace reone {

namespace resource {

// Cosmetic Telos plantings, in room coordinates. No scripts or walkmesh edits.
struct FloraSite { const char *room; int kind; glm::vec3 base; float size; };
static const FloraSite floraSites[]={
{"231tela",0,{0.5812f,24.7379f,111.2325f},1.0000f},
{"231tela",0,{-2.0048f,26.9423f,111.3105f},1.0000f},
{"231tela",0,{2.0546f,29.5442f,111.3871f},1.0000f},
{"231tela",0,{15.7113f,29.8824f,111.3868f},1.0000f},
{"231tela",0,{13.3196f,32.8900f,111.3860f},1.0000f},
{"231tela",0,{16.4593f,35.1165f,111.3890f},1.0000f},
{"231tela",0,{34.5700f,25.2840f,111.4193f},1.0000f},
{"231tela",0,{32.4844f,20.9505f,111.4860f},1.0000f},
{"231tela",0,{51.8742f,15.8223f,111.4137f},1.0000f},
{"231tela",0,{49.7747f,13.0840f,111.4357f},1.0000f},
{"231tela",0,{-17.8014f,-13.8753f,112.2392f},1.0000f},
{"231tela",0,{-13.5104f,-31.0134f,110.7697f},1.0000f},
{"231tela",0,{-14.6043f,-27.5629f,110.8567f},1.0000f},
{"231tela",0,{-17.6418f,-29.6143f,111.0176f},1.0000f},
{"231tela",0,{4.1160f,-41.1935f,110.8610f},1.0000f},
{"231tela",0,{9.2869f,-40.9895f,110.7315f},1.0000f},
{"231tela",0,{5.5561f,-37.8504f,111.1021f},1.0000f},
{"231tela",0,{4.9600f,-59.8897f,110.7609f},1.0000f},
{"231tela",0,{5.4587f,-55.1871f,110.4253f},1.0000f},
{"231tela",0,{1.4914f,-57.7277f,110.7554f},1.0000f},
{"231tela",0,{19.6027f,-10.2017f,112.1125f},1.0000f},
{"231tela",0,{16.9493f,-14.0747f,111.6997f},1.0000f},
{"231tela",1,{2.8920f,26.0080f,111.2944f},1.1859f},
{"231tela",1,{3.4939f,27.2458f,111.3332f},0.7666f},
{"231tela",2,{-0.3794f,29.4504f,111.3698f},1.3165f},
{"231tela",2,{0.0130f,28.7353f,111.3497f},1.1566f},
{"231tela",2,{0.0388f,28.1912f,111.3334f},1.1288f},
{"231tela",2,{2.0924f,25.9486f,111.2825f},1.2473f},
{"231tela",2,{1.4467f,26.5186f,111.2918f},0.8650f},
{"231tela",2,{1.8185f,26.2599f,111.2867f},0.8956f},
{"231tela",2,{2.1270f,27.2422f,111.3179f},1.0737f},
{"231tela",2,{2.2169f,26.4440f,111.2965f},1.1552f},
{"231tela",1,{18.4220f,29.4852f,111.3871f},0.7217f},
{"231tela",2,{17.5634f,31.2119f,111.3866f},1.1000f},
{"231tela",2,{17.6908f,30.8060f,111.3867f},1.2718f},
{"231tela",2,{16.3279f,32.7922f,111.3860f},1.0941f},
{"231tela",2,{16.8135f,31.8578f,111.3863f},1.3377f},
{"231tela",2,{17.0869f,31.7102f,111.3864f},0.8641f},
{"231tela",2,{16.9092f,32.8896f,111.3861f},0.7877f},
{"231tela",2,{16.0539f,32.6364f,111.3861f},0.7794f},
{"231tela",2,{15.6501f,31.6281f,111.3863f},1.0939f},
{"231tela",1,{31.2281f,23.5238f,111.4605f},0.9977f},
{"231tela",1,{36.5809f,21.2625f,111.4547f},1.0114f},
{"231tela",2,{31.3821f,22.5791f,111.4749f},1.3438f},
{"231tela",2,{35.4133f,22.2710f,111.4522f},0.8670f},
{"231tela",2,{35.3984f,23.3612f,111.4403f},1.2772f},
{"231tela",2,{34.2749f,23.2575f,111.4419f},1.2068f},
{"231tela",2,{34.8775f,23.5722f,111.4381f},1.2026f},
{"231tela",2,{34.5503f,22.2617f,111.4525f},1.0233f},
{"231tela",1,{49.7115f,16.3827f,111.4336f},1.1828f},
{"231tela",2,{52.2809f,13.5163f,111.4111f},0.9169f},
{"231tela",2,{51.9222f,13.7377f,111.4189f},0.9491f},
{"231tela",2,{51.9095f,13.2250f,111.4113f},0.7497f},
{"231tela",2,{52.9961f,14.3810f,111.4118f},0.9042f},
{"231tela",1,{-15.4388f,-11.7990f,111.9251f},0.9119f},
{"231tela",1,{-16.2533f,-10.6952f,111.9918f},1.0273f},
{"231tela",2,{-19.4807f,-13.1360f,112.4320f},1.0829f},
{"231tela",2,{-17.6986f,-11.9654f,112.2523f},0.8021f},
{"231tela",1,{-18.7587f,-27.7939f,111.2003f},0.6716f},
{"231tela",2,{-18.1025f,-27.6022f,111.1554f},1.1690f},
{"231tela",2,{-16.4038f,-27.6821f,111.0055f},1.0942f},
{"231tela",2,{-17.6261f,-27.3912f,111.1248f},1.1621f},
{"231tela",2,{-15.5079f,-29.6103f,110.8662f},1.2339f},
{"231tela",1,{6.9484f,-39.5655f,110.9206f},0.7259f},
{"231tela",2,{9.2637f,-39.1481f,110.7581f},1.0753f},
{"231tela",2,{7.7161f,-42.2505f,110.6944f},1.2286f},
{"231tela",2,{7.7965f,-42.8760f,110.7241f},1.3331f},
{"231tela",2,{6.8430f,-43.3220f,110.7791f},1.1326f},
{"231tela",2,{8.1721f,-42.7902f,110.7071f},1.2459f},
{"231tela",2,{7.2840f,-41.5619f,110.7511f},1.0491f},
{"231tela",2,{2.6993f,-59.2236f,110.7981f},0.9937f},
{"231tela",2,{2.3850f,-59.4686f,110.8344f},1.0136f},
{"231tela",2,{3.5387f,-57.9594f,110.6546f},1.3266f},
{"231tela",2,{4.3443f,-56.6538f,110.5087f},0.9544f},
{"231tela",2,{5.3909f,-56.9071f,110.5533f},1.2644f},
{"231tela",2,{5.6769f,-57.7238f,110.6254f},0.9349f},
{"231tela",1,{16.9674f,-8.9974f,112.4344f},0.6602f},
{"231tela",2,{21.0123f,-11.7827f,111.8063f},0.8557f},
{"231tela",2,{20.7021f,-11.8470f,111.8148f},1.1669f},
{"231tela",1,{-6.3221f,22.0359f,111.2275f},1.0629f},
{"231tela",1,{-5.1682f,22.6814f,111.2913f},0.6728f},
{"231tela",1,{-10.2113f,22.2350f,111.3456f},1.0297f},
{"231tela",2,{-7.1638f,21.7247f,111.1488f},0.8018f},
{"231tela",2,{-6.9958f,21.3725f,111.0639f},1.2520f},
{"231tela",2,{-7.2396f,22.0073f,111.2172f},1.2820f},
{"231tela",1,{-1.2521f,16.4174f,111.3034f},0.9415f},
{"231tela",2,{-2.8071f,15.3241f,111.2996f},0.9380f},
{"231tela",2,{-2.4419f,15.4562f,111.3035f},1.1187f},
{"231tela",2,{-3.1392f,15.6680f,111.2811f},1.2523f},
{"231tela",2,{-2.5579f,15.9903f,111.2837f},1.1653f},
{"231tela",2,{-2.9738f,16.0617f,111.2721f},0.9301f},
{"231tela",2,{-3.4486f,16.3210f,111.2532f},1.3340f},
{"231tela",2,{-3.6125f,15.4890f,111.2763f},0.9986f},
{"231tela",2,{-2.7040f,16.4754f,111.2648f},0.7313f},
{"231tela",2,{-4.0116f,17.0328f,111.2177f},0.8531f},
{"231tela",2,{-2.8767f,15.6033f,111.2890f},1.0253f},
{"231tela",1,{6.0413f,20.5814f,111.2800f},0.9582f},
{"231tela",1,{6.9691f,21.9037f,111.2492f},1.1634f},
{"231tela",1,{7.2865f,24.5271f,111.2867f},0.6880f},
{"231tela",1,{4.2239f,24.0696f,111.2615f},1.1323f},
{"231tela",1,{4.7874f,26.2186f,111.3159f},0.9252f},
{"231tela",1,{4.4287f,20.4290f,111.2695f},0.9943f},
{"231tela",2,{3.3633f,22.5190f,111.2134f},0.7545f},
{"231tela",2,{3.7833f,21.8757f,111.2029f},1.1022f},
{"231tela",2,{5.1871f,21.9984f,111.2235f},0.9217f},
{"231tela",2,{3.7277f,22.8677f,111.2269f},1.1776f},
{"231tela",2,{4.6974f,22.0659f,111.2170f},0.8223f},
{"231tela",2,{4.3578f,21.2918f,111.2283f},1.0590f},
{"231tela",2,{3.6605f,21.6100f,111.2044f},1.1217f},
{"231tela",2,{3.4102f,21.8737f,111.1979f},0.9753f},
{"231tela",2,{3.2280f,21.2843f,111.2129f},1.0191f},
{"231tela",2,{3.7918f,22.1558f,111.2100f},0.7651f},
{"231tela",2,{1.8752f,22.0620f,111.1826f},1.3089f},
{"231tela",2,{2.7128f,22.6203f,111.2075f},1.0419f},
{"231tela",2,{2.6597f,22.1431f,111.1949f},1.0386f},
{"231tela",1,{3.0204f,8.2098f,111.7818f},0.7449f},
{"231tela",1,{-0.1009f,7.9966f,111.6184f},1.1730f},
{"231tela",1,{-1.1518f,10.9289f,111.4790f},0.8205f},
{"231tela",2,{2.4564f,7.4533f,111.7724f},1.2945f},
{"231tela",2,{2.0834f,8.3409f,111.7273f},0.8436f},
{"231tela",2,{1.6764f,7.5751f,111.7267f},1.1787f},
{"231tela",2,{2.0718f,8.8573f,111.7121f},0.9650f},
{"231tela",2,{1.3003f,8.1001f,111.6915f},1.1292f},
{"231tela",2,{1.5179f,7.3723f,111.7238f},1.3256f},
{"231tela",1,{14.8325f,2.4549f,112.1408f},1.0826f},
{"231tela",1,{13.5950f,5.6921f,111.9233f},0.8922f},
{"231tela",1,{16.4389f,4.7684f,112.1599f},1.1767f},
{"231tela",1,{17.9257f,3.4599f,112.3498f},0.7050f},
{"231tela",1,{13.6478f,1.1227f,112.1115f},0.7923f},
{"231tela",1,{15.9716f,0.7978f,112.3264f},0.9103f},
{"231tela",2,{13.3390f,1.9592f,112.0405f},1.3137f},
{"231tela",2,{13.7929f,2.9572f,112.0268f},1.3391f},
{"231tela",2,{14.2031f,2.6010f,112.0795f},0.8112f},
{"231tela",2,{13.0323f,1.3201f,112.0486f},1.1041f},
{"231tela",2,{12.9499f,1.6674f,112.0230f},1.2512f},
{"231tela",2,{15.7078f,1.8481f,112.2477f},1.2979f},
{"231tela",2,{16.0759f,1.6730f,112.2884f},1.1634f},
{"231tela",2,{16.0715f,2.4399f,112.2469f},1.2605f},
{"231tela",2,{16.6169f,2.1294f,112.3099f},0.9153f},
{"231tela",2,{16.3609f,2.1914f,112.2848f},1.2864f},
{"231tela",2,{15.1944f,0.8369f,112.2583f},0.8668f},
{"231tela",1,{-12.0476f,-18.1377f,111.5038f},0.7538f},
{"231tela",1,{-13.7319f,-19.6683f,111.4242f},0.8301f},
{"231tela",1,{-10.6098f,-20.9725f,111.3536f},0.8852f},
{"231tela",2,{-11.8056f,-20.1513f,111.3557f},1.1309f},
{"231tela",2,{-12.0659f,-21.0592f,111.2987f},0.7747f},
{"231tela",2,{-10.7964f,-21.7749f,111.3331f},0.8198f},
{"231tela",2,{-11.7068f,-20.4740f,111.3421f},1.1678f},
{"231tela",2,{-10.9894f,-21.5113f,111.3288f},0.9602f},
{"231tela",2,{-11.6054f,-22.0073f,111.2966f},1.0665f},
{"231tela",2,{-12.1171f,-22.5326f,111.2474f},1.3312f},
{"231tela",2,{-11.0001f,-21.9479f,111.3223f},0.7522f},
{"231tela",1,{24.8811f,-30.0502f,110.7786f},0.9314f},
{"231tela",1,{28.6085f,-31.5454f,111.2643f},0.8608f},
{"231telb",0,{-11.6610f,-9.1888f,110.7510f},1.0000f},
{"231telb",0,{-13.0160f,-13.3645f,110.9678f},1.0000f},
{"231telb",0,{-15.3671f,-8.9454f,110.7112f},1.0000f},
{"231telb",0,{3.0615f,17.4670f,109.1405f},1.0000f},
{"231telb",0,{5.2752f,13.3116f,109.8144f},1.0000f},
{"231telb",1,{-15.6060f,-13.0773f,110.9269f},1.0860f},
{"231telb",1,{-12.4010f,-11.3116f,110.8536f},0.6535f},
{"231telb",2,{-14.6715f,-12.3079f,110.8909f},1.0091f},
{"231telb",2,{-14.5217f,-12.5319f,110.9054f},0.8653f},
{"231telb",2,{-13.8482f,-11.5446f,110.8539f},1.1820f},
{"231telb",2,{-13.5388f,-11.2460f,110.8393f},1.1954f},
{"231telb",2,{-13.1003f,-11.4264f,110.8539f},1.2864f},
{"231telb",2,{-13.8050f,-10.6779f,110.7974f},1.2089f},
{"231telb",1,{5.1342f,16.8401f,109.2156f},1.0241f},
{"231telb",1,{7.9555f,15.4458f,109.6444f},1.0443f},
{"231telb",1,{7.0846f,17.2473f,109.5210f},0.7344f},
{"231telb",2,{3.5729f,14.4154f,109.5866f},0.9142f},
{"231telb",2,{4.3443f,15.1755f,109.4505f},0.9263f},
{"231telb",2,{3.4729f,15.0930f,109.4872f},0.7631f},
{"231telc",0,{-11.7139f,-9.8575f,98.0423f},1.0000f},
{"231telc",0,{-7.9398f,-10.7575f,98.1208f},1.0000f},
{"231telc",0,{-22.5066f,-28.5188f,103.4954f},1.0000f},
{"231telc",1,{-6.8591f,-6.8183f,97.4336f},1.1787f},
{"231telc",1,{-10.3716f,-12.2765f,98.5695f},1.0890f},
{"231telc",2,{-8.0333f,-7.9962f,97.6463f},1.2660f},
{"231telc",2,{-9.3506f,-7.2618f,97.5810f},1.0955f},
{"231telc",2,{-8.0729f,-7.2959f,97.5440f},1.0813f},
{"231telc",2,{-8.8266f,-8.2224f,97.7058f},1.2889f},
{"231telc",2,{-9.4980f,-8.5620f,97.7780f},1.0149f},
{"231telc",2,{-8.1452f,-6.8557f,97.4814f},1.0069f},
{"231telc",1,{-17.4451f,-27.6930f,103.1944f},0.7516f},
{"231telc",2,{-20.8047f,-28.9314f,103.6651f},1.0649f},
{"231telc",2,{-19.3170f,-28.0971f,103.4055f},0.9995f},
{"231telc",2,{-19.6831f,-27.8717f,103.3923f},0.7390f},
{"231teld",0,{-23.4690f,59.9722f,94.1868f},1.0000f},
{"231teld",0,{-25.2530f,62.8756f,94.2163f},1.0000f},
{"231teld",0,{-27.4529f,59.3160f,94.2522f},1.0000f},
{"231teld",0,{-1.7875f,114.5147f,93.0701f},1.0000f},
{"231teld",0,{1.9191f,112.1687f,92.9045f},1.0000f},
{"231teld",0,{44.7701f,87.3484f,93.6064f},1.0000f},
{"231teld",0,{40.3482f,88.5475f,93.7300f},1.0000f},
{"231teld",1,{-0.5930f,116.4859f,93.2086f},0.8480f},
{"231teld",1,{1.2281f,116.0916f,93.1569f},0.7858f},
{"231teld",2,{2.0357f,115.0921f,93.0694f},0.7625f},
{"231teld",2,{2.8086f,115.3056f,93.0717f},1.3399f},
{"231teld",2,{1.1649f,114.9432f,93.0735f},0.8731f},
{"231teld",2,{2.6204f,115.9648f,93.1235f},0.7378f},
{"231teld",2,{1.9881f,116.5937f,93.1807f},1.0916f},
{"231teld",2,{0.5109f,116.1914f,93.1767f},0.8396f},
{"231teld",1,{41.7864f,90.1661f,93.4514f},1.1232f},
{"231teld",1,{45.6039f,89.6693f,93.6150f},1.0469f},
{"231teld",2,{45.2906f,85.6224f,93.6565f},0.9998f},
{"231teld",2,{42.7121f,88.6269f,93.5079f},0.9191f},
{"231teld",2,{42.5414f,89.3849f,93.4944f},1.0897f},
{"231teld",2,{42.4412f,88.3429f,93.4991f},1.3183f},
{"231tele",0,{-2.4574f,1.2512f,102.4616f},1.0000f},
{"233tele",0,{-2.4574f,1.2512f,102.4616f},1.0000f},
{"231tele",0,{0.9711f,2.5311f,102.7261f},1.0000f},
{"233tele",0,{0.9711f,2.5311f,102.7261f},1.0000f},
{"231tele",0,{-8.4822f,-1.6776f,102.3241f},1.0000f},
{"233tele",0,{-8.4822f,-1.6776f,102.3241f},1.0000f},
{"231tele",0,{15.5824f,-6.6915f,102.5111f},1.0000f},
{"233tele",0,{15.5824f,-6.6915f,102.5111f},1.0000f},
{"231tele",0,{12.0810f,-9.5219f,102.3957f},1.0000f},
{"233tele",0,{12.0810f,-9.5219f,102.3957f},1.0000f},
{"231tele",0,{16.6426f,7.0519f,103.4565f},1.0000f},
{"233tele",0,{16.6426f,7.0519f,103.4565f},1.0000f},
{"231tele",0,{15.8474f,11.3726f,103.7441f},1.0000f},
{"233tele",0,{15.8474f,11.3726f,103.7441f},1.0000f},
{"231tele",0,{19.8987f,6.5337f,103.3907f},1.0000f},
{"233tele",0,{19.8987f,6.5337f,103.3907f},1.0000f},
{"231tele",1,{-0.0497f,-1.2617f,102.5128f},0.9770f},
{"233tele",1,{-0.0497f,-1.2617f,102.5128f},0.9770f},
{"231tele",2,{-3.6989f,2.4739f,102.3117f},1.1234f},
{"233tele",2,{-3.6989f,2.4739f,102.3117f},1.1234f},
{"231tele",2,{-2.0592f,3.1046f,102.3281f},0.7671f},
{"233tele",2,{-2.0592f,3.1046f,102.3281f},0.7671f},
{"231tele",1,{-8.0615f,2.2466f,102.2932f},0.8363f},
{"233tele",1,{-8.0615f,2.2466f,102.2932f},0.8363f},
{"231tele",1,{-8.4742f,3.3742f,102.2544f},0.9023f},
{"233tele",1,{-8.4742f,3.3742f,102.2544f},0.9023f},
{"231tele",2,{-8.4513f,0.2360f,102.3241f},0.9912f},
{"233tele",2,{-8.4513f,0.2360f,102.3241f},0.9912f},
{"231tele",2,{-9.9485f,-0.2941f,102.3241f},1.2146f},
{"233tele",2,{-9.9485f,-0.2941f,102.3241f},1.2146f},
{"231tele",1,{13.1677f,-6.6399f,102.5150f},0.8043f},
{"233tele",1,{13.1677f,-6.6399f,102.5150f},0.8043f},
{"231tele",1,{11.9800f,-7.1320f,102.4967f},0.9596f},
{"233tele",1,{11.9800f,-7.1320f,102.4967f},0.9596f},
{"231tele",1,{11.3915f,-5.7412f,102.5566f},1.0305f},
{"233tele",1,{11.3915f,-5.7412f,102.5566f},1.0305f},
{"231tele",1,{13.5039f,-7.7542f,102.4673f},0.7413f},
{"233tele",1,{13.5039f,-7.7542f,102.4673f},0.7413f},
{"231tele",2,{13.9577f,-9.3922f,102.3973f},1.1095f},
{"233tele",2,{13.9577f,-9.3922f,102.3973f},1.1095f},
{"231tele",1,{20.5897f,9.2595f,103.6043f},0.9357f},
{"233tele",1,{20.5897f,9.2595f,103.6043f},0.9357f},
{"231tele",1,{16.9678f,9.5535f,103.6266f},0.8048f},
{"233tele",1,{16.9678f,9.5535f,103.6266f},0.8048f},
{"231tele",1,{18.5772f,10.2484f,103.6710f},1.0556f},
{"233tele",1,{18.5772f,10.2484f,103.6710f},1.0556f},
{"231tele",2,{19.1121f,8.4381f,103.5538f},0.7610f},
{"233tele",2,{19.1121f,8.4381f,103.5538f},0.7610f},
{"231tele",2,{19.6405f,8.6569f,103.5671f},0.8803f},
{"233tele",2,{19.6405f,8.6569f,103.5671f},0.8803f},
{"231tele",2,{20.8305f,8.3856f,103.5296f},1.2522f},
{"233tele",2,{20.8305f,8.3856f,103.5296f},1.2522f},
{"231tele",2,{18.0760f,8.6129f,103.5663f},1.1010f},
{"233tele",2,{18.0760f,8.6129f,103.5663f},1.1010f},
{"231tele",2,{18.4468f,9.3945f,103.6163f},1.0870f},
{"233tele",2,{18.4468f,9.3945f,103.6163f},1.0870f},
{"231tele",2,{19.1964f,9.3197f,103.6103f},0.9040f},
{"233tele",2,{19.1964f,9.3197f,103.6103f},0.9040f},
{"231tele",2,{18.3507f,8.7709f,103.5764f},1.0223f},
{"233tele",2,{18.3507f,8.7709f,103.5764f},1.0223f},
{"231tele",1,{5.5252f,-0.1828f,102.8172f},0.9446f},
{"233tele",1,{5.5252f,-0.1828f,102.8172f},0.9446f},
{"231tele",1,{1.8979f,-3.1128f,102.5463f},0.6907f},
{"233tele",1,{1.8979f,-3.1128f,102.5463f},0.6907f},
{"231tele",1,{0.7689f,-3.0195f,102.4844f},0.6927f},
{"233tele",1,{0.7689f,-3.0195f,102.4844f},0.6927f},
{"231tele",2,{1.9364f,-4.2287f,102.4796f},0.8015f},
{"233tele",2,{1.9364f,-4.2287f,102.4796f},0.8015f},
{"231tele",2,{2.4880f,-4.0690f,102.5033f},1.3086f},
{"233tele",2,{2.4880f,-4.0690f,102.5033f},1.3086f},
{"231tele",2,{2.8317f,-3.2953f,102.5592f},1.3452f},
{"233tele",2,{2.8317f,-3.2953f,102.5592f},1.3452f},
{"231tele",2,{4.5722f,-2.5051f,102.6514f},1.2675f},
{"233tele",2,{4.5722f,-2.5051f,102.6514f},1.2675f},
{"231tele",2,{4.2725f,-2.1941f,102.6628f},1.3043f},
{"233tele",2,{4.2725f,-2.1941f,102.6628f},1.3043f},
{"231tele",2,{4.4873f,-2.8529f,102.6280f},1.2467f},
{"233tele",2,{4.4873f,-2.8529f,102.6280f},1.2467f},
{"231tele",2,{2.9358f,-1.8054f,102.6428f},1.0457f},
{"233tele",2,{2.9358f,-1.8054f,102.6428f},1.0457f},
{"231tele",2,{3.6664f,-2.3240f,102.6395f},0.8862f},
{"233tele",2,{3.6664f,-2.3240f,102.6395f},0.8862f},
{"231tele",2,{3.2674f,-2.5314f,102.6168f},0.9011f},
{"233tele",2,{3.2674f,-2.5314f,102.6168f},0.9011f},
{"231tele",1,{10.8200f,-4.6847f,102.5933f},0.6782f},
{"233tele",1,{10.8200f,-4.6847f,102.5933f},0.6782f},
{"231tele",1,{12.4592f,-2.3169f,102.7416f},0.9309f},
{"233tele",1,{12.4592f,-2.3169f,102.7416f},0.9309f},
{"231tele",2,{10.6681f,-3.1824f,102.6799f},0.7377f},
{"233tele",2,{10.6681f,-3.1824f,102.6799f},0.7377f},
{"231tele",2,{9.6142f,-3.2063f,102.6744f},0.8856f},
{"233tele",2,{9.6142f,-3.2063f,102.6744f},0.8856f},
{"231tele",2,{10.5283f,-3.5306f,102.6574f},0.9562f},
{"233tele",2,{10.5283f,-3.5306f,102.6574f},0.9562f},
{"231tele",2,{10.1271f,-2.8594f,102.6983f},1.2177f},
{"233tele",2,{10.1271f,-2.8594f,102.6983f},1.2177f},
{"231tele",2,{11.2371f,-2.6466f,102.7160f},1.0864f},
{"233tele",2,{11.2371f,-2.6466f,102.7160f},1.0864f},
{"231tele",2,{9.7314f,-2.5155f,102.7185f},0.9518f},
{"233tele",2,{9.7314f,-2.5155f,102.7185f},0.9518f},
{"231tele",2,{10.0756f,-3.9345f,102.6301f},1.2755f},
{"233tele",2,{10.0756f,-3.9345f,102.6301f},1.2755f},
{"231tele",2,{9.4269f,-4.1013f,102.6170f},1.2251f},
{"233tele",2,{9.4269f,-4.1013f,102.6170f},1.2251f},
{"231tele",1,{16.5180f,3.0541f,103.1182f},0.8008f},
{"233tele",1,{16.5180f,3.0541f,103.1182f},0.8008f},
{"231tele",1,{12.2356f,3.4703f,103.1476f},0.9163f},
{"233tele",1,{12.2356f,3.4703f,103.1476f},0.9163f},
{"231tele",1,{16.5179f,0.1461f,102.9009f},0.7932f},
{"233tele",1,{16.5179f,0.1461f,102.9009f},0.7932f},
{"231tele",1,{14.1654f,1.4657f,102.9826f},0.9163f},
{"233tele",1,{14.1654f,1.4657f,102.9826f},0.9163f},
{"231tele",1,{17.7848f,3.5821f,103.1638f},1.0007f},
{"233tele",1,{17.7848f,3.5821f,103.1638f},1.0007f},
{"231tele",1,{15.8751f,5.0057f,103.2829f},0.7036f},
{"233tele",1,{15.8751f,5.0057f,103.2829f},0.7036f},
{"231tele",2,{15.2213f,1.0668f,102.9581f},1.2783f},
{"233tele",2,{15.2213f,1.0668f,102.9581f},1.2783f},
{"231tele",2,{15.5959f,0.2392f,102.9061f},1.0254f},
{"233tele",2,{15.5959f,0.2392f,102.9061f},1.0254f},
{"231tele",2,{15.2059f,0.7123f,102.9357f},1.0269f},
{"233tele",2,{15.2059f,0.7123f,102.9357f},1.0269f},
{"231tele",2,{15.7613f,1.5850f,102.9932f},0.7357f},
{"233tele",2,{15.7613f,1.5850f,102.9932f},0.7357f},
{"231tele",2,{15.5328f,1.7904f,103.0104f},1.0205f},
{"233tele",2,{15.5328f,1.7904f,103.0104f},1.0205f},
{"231tele",2,{15.1871f,3.2027f,103.1298f},1.0267f},
{"233tele",2,{15.1871f,3.2027f,103.1298f},1.0267f},
{"231tele",2,{15.2543f,3.4898f,103.1542f},1.2876f},
{"233tele",2,{15.2543f,3.4898f,103.1542f},1.2876f},
{"231tele",2,{15.6056f,2.5846f,103.0777f},1.2390f},
{"233tele",2,{15.6056f,2.5846f,103.0777f},1.2390f},
{"231tele",2,{14.9841f,2.2808f,103.0515f},0.8616f},
{"233tele",2,{14.9841f,2.2808f,103.0515f},0.8616f},
{"231tele",2,{14.2821f,3.2199f,103.1306f},0.7678f},
{"233tele",2,{14.2821f,3.2199f,103.1306f},0.7678f},
{"231tele",2,{15.5931f,3.6754f,103.1701f},0.9672f},
{"233tele",2,{15.5931f,3.6754f,103.1701f},0.9672f},
{"233telg",0,{14.7022f,2.0429f,109.7867f},1.0000f},
{"233telg",0,{17.9148f,1.2450f,110.0805f},1.0000f},
{"233telg",0,{-35.0930f,22.5496f,110.3667f},1.0000f},
{"233telg",0,{-29.4649f,21.5893f,109.4014f},1.0000f},
{"233telg",0,{-30.2640f,24.9506f,109.4325f},1.0000f},
{"233telg",1,{-13.8682f,-27.7808f,109.2099f},1.1326f},
{"233telg",2,{-10.4585f,-30.0100f,109.3775f},1.0939f},
{"233telg",2,{-10.6400f,-29.1671f,109.2925f},0.8293f},
{"233telg",2,{-10.1851f,-28.3440f,109.1995f},0.8501f},
{"233telg",2,{-10.1958f,-29.7817f,109.3495f},1.3285f},
{"233telg",2,{-10.7886f,-28.6978f,109.2459f},1.1408f},
{"233telg",2,{-11.7406f,-29.0014f,109.2926f},1.0657f},
{"233telg",2,{-11.7964f,-29.3726f,109.3322f},0.7560f},
{"233telg",2,{-12.6855f,-29.4277f,109.3522f},1.2910f},
{"233telg",2,{13.3515f,0.3487f,109.2284f},1.0913f},
{"233telg",2,{13.9113f,0.2485f,109.3473f},1.1597f},
{"233telg",2,{14.1441f,0.0990f,109.3817f},1.3054f},
{"233telg",1,{-33.1351f,25.4362f,110.3215f},1.1846f},
{"233telg",1,{-34.0351f,24.9232f,110.4597f},1.1828f},
{"233telg",2,{-30.2656f,23.2047f,109.5433f},0.8943f},
{"233telg",2,{-31.2922f,23.2006f,109.6936f},0.7981f},
{"233telg",2,{-31.8085f,22.9725f,109.7845f},1.0510f},
{"233telg",2,{-30.7201f,22.9582f,109.6264f},1.2239f},
{"233telg",2,{-32.0421f,22.6049f,109.8434f},0.8324f},
{"233telg",2,{-31.2286f,21.4781f,109.6488f},0.9615f},
{"233telg",2,{-32.3464f,21.5334f,109.8173f},1.2803f},
{"233telg",2,{-31.9022f,21.6512f,109.7634f},0.9909f},
{"233telg",2,{-32.1178f,21.0407f,109.7379f},0.9384f},
{"233telg",2,{-31.7687f,21.0834f,109.6909f},1.1386f},
};
static void plantRoom(const std::string &key, Model &room, Model &nursery) {
    using V=glm::vec3;
    using Part=ModelNode::TriangleMesh;
    const auto root=room.rootNode();
    const V up(0,0,1);
    uint16_t number=50000;
    unsigned seed=9137;
    auto rand01=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return (seed>>8)/16777216.f;};
    auto radial=[](float a){return V(std::cos(a),std::sin(a),0);};
    auto add=[&](V at,glm::quat rot,std::shared_ptr<Part> part){
        while(room.getNodeByNumber(number)) ++number;
        auto node=std::make_shared<ModelNode>(number,"fbplant"+std::to_string(number),at,rot,false,root.get());
        node->setMesh(part);
        root->addChild(node);
        ++number;
    };
    std::vector<Mesh::Vertex> verts;
    std::vector<Mesh::Face> faces;
    auto flush=[&](){
        if(verts.empty())return;
        auto layout=Mesh::VertexLayoutBuilder().stride(40).offPosition(0).offNormals(12).offUV1(24).offUV2(32).build();
        auto part=std::make_shared<Part>();
        part->mesh=std::make_shared<Mesh>(std::move(verts),layout,std::move(faces));
        part->render=true; part->diffuseMap="fb_tel_flora"; part->lightmap="fb_tel_fill";
        add(V(0),glm::quat(1,0,0,0),part);
        verts.clear(); faces.clear();
    };
    auto vertex=[&](V pos,int tone,float light,V norm){
        verts.push_back(Mesh::VertexBuilder().position(pos).normal(norm).uv1({(tone+.5f)/12.f,light}).uv2({.5f,.5f}).build());
    };
    auto tri=[&](int a,int b,int c){
        faces.emplace_back(std::array<uint16_t,3>{uint16_t(a),uint16_t(b),uint16_t(c)});
        faces.emplace_back(std::array<uint16_t,3>{uint16_t(c),uint16_t(b),uint16_t(a)});
    };
    auto leaf=[&](V start,V delta,V side,float lift,int tone,float sun){
        auto base=verts.size();
        V mid=start+delta*.48f+lift*up;
        V normal=glm::normalize(glm::cross(delta,side));
        if(normal.z<0)normal=-normal;
        vertex(start,tone,.12f,normal);
        vertex(mid-side,tone,.49f*sun,normal);
        vertex(mid+side,tone,.61f*sun,normal);
        vertex(mid+up*(.32f*glm::length(side)),tone,.88f*sun,normal);
        vertex(start+delta,tone,.99f*sun,normal);
        tri(base,base+1,base+3);tri(base,base+3,base+2);
        const bool petal=tone>=5 && tone<11;
        V shoulder=start+delta*(petal?.86f:.76f)+up*lift*.67f;
        V w=side*(petal?.83f:.57f);
        vertex(shoulder-w,tone,.69f*sun,normal);vertex(shoulder+w,tone,.8f*sun,normal);
        tri(base+1,base+5,base+3);tri(base+3,base+6,base+2);
        tri(base+3,base+5,base+4);tri(base+3,base+4,base+6);
    };
    auto stem=[&](V from,V to,float r){
        for(int i=0;i<3;i++){
            int b=int(verts.size());
            V side=radial(i*2.094395f),next=radial((i+1)*2.094395f);
            vertex(from+side*r,0,.2f,side);vertex(from+next*r,0,.25f,next);
            vertex(to+next*(r*.42f),0,.77f,next);vertex(to+side*(r*.42f),0,.69f,side);
            tri(b,b+1,b+2);tri(b,b+2,b+3);
        }
    };
    int trees=0, shrubs=0, flowers=0;
    for(const auto &s:floraSites){
        if(key!=s.room)continue;
        V soil=s.base-.055f*up;
        float offset=rand01()*6.283185f;
        if(!s.kind){
            // Reference both meshes on the existing room model; rotate them as one.
            const char *types[]={"small","normal","medium","tall"};
            std::string tree=std::string("tree_")+types[trees%4];
            auto trunk=nursery.getNodeByName(tree+"01");
            auto crown=nursery.getNodeByName(tree+"_leaves01");
            if(!trunk||!crown||!trunk->mesh()||!crown->mesh())continue;
            auto origin=V(trunk->absoluteTransform()[3]);
            auto turn=glm::angleAxis(offset,up);
            for(auto &source:{trunk,crown}){
                const auto &m=source->absoluteTransform();
                add(soil+turn*(V(m[3])-origin)-.09f*up,turn*glm::quat_cast(glm::mat3(m)),source->mesh());
            }
            ++trees;
            continue;
        }
        if(verts.size()>57000)flush();
        float size=s.size;
        if(s.kind==1){
            ++shrubs;
            int shade=1+int(rand01()*3);
            for(int j=0;j<12;++j){
                float angle=offset+j*2.4f;
                V axis=radial(angle);
                float radius=.12f+.55f*(j/12.f);
                V branch=(axis*radius+up*((1.f-radius*.77f)*(.78f+.37f*rand01())))*size;
                stem(soil,soil+branch,.015f*size);
                for(int l=0;l<18;l++){
                    V dir=radial(angle+l*2.4f);
                    float t=.19f+.81f*l/17;
                    float len=size*(.18f+.13f*rand01())*(1.22f-.43f*t);
                    leaf(soil+t*branch,(dir+up*(rand01()*.87f-.14f))*len,
                         glm::cross(up,dir)*(.27f*len),.25f*len,l%5?shade:4,.55f+.44f*t);
                }
            }
        }else{
            ++flowers;
            int petal=5+int(rand01()*3)*2;
            for(int i=0;i<3;++i){
                V top=soil+size*(up*(.42f+.24f*rand01())+radial(offset+2.09f*i)*(.08f+.16f*rand01()));
                stem(soil,top,.0065f*size);
                for(int j=0;j<5;j++){
                    V dir=radial(offset+j*2.4f+i);
                    leaf(glm::mix(soil,top,.16f+j*.106f),size*(.14f*dir+.11f*up),glm::cross(up,dir)*(.027f*size),.044f*size,2,.97f);
                }
                for(int j=0;j<7;j++){
                    V dir=radial(offset+j*.897598f);
                    leaf(top,(.092f*dir+(.037f+.036f*rand01())*up)*size,glm::cross(up,dir)*(.032f*size),.008f*size,petal+j%2,1.f);
                    leaf(top+.023f*size*up,.036f*size*dir,.019f*size*glm::cross(up,dir),.008f*size,11,1.f);
                }
            }
        }
    }
    flush();
    std::fprintf(stderr,"FLORA %s trees=%d shrubs=%d flowers=%d batches=%u\n",key.c_str(),trees,shrubs,flowers,unsigned(number-50000));
}

void Models::clear() {
    _cache.clear();
}

std::shared_ptr<Model> Models::get(const std::string &resRef) {
    // "null" (MDL) and "****" (2DA) are the data's spellings of "none".
    if (resRef.empty() || resRef == "null" || resRef == "NULL" || resRef == "****") {
        return nullptr;
    }
    auto lcResRef = boost::to_lower_copy(resRef);
    auto maybeModel = _cache.find(lcResRef);
    if (maybeModel != _cache.end()) {
        return maybeModel->second;
    }
    auto inserted = _cache.insert(std::make_pair(lcResRef, doGet(lcResRef)));
    return inserted.first->second;
}

std::shared_ptr<Model> Models::getOptional(const std::string &resRef) {
    if (resRef.empty() || resRef == "null" || resRef == "NULL" || resRef == "****") {
        return nullptr;
    }
    auto lcResRef = boost::to_lower_copy(resRef);
    auto maybeModel = _cache.find(lcResRef);
    if (maybeModel != _cache.end()) {
        return maybeModel->second;
    }
    auto inserted = _cache.insert(std::make_pair(lcResRef, doGet(lcResRef, /*reportMissing=*/false)));
    return inserted.first->second;
}

std::shared_ptr<Model> Models::doGet(const std::string &resRef, bool reportMissing) {
    std::string perfName = resRef + ".mdl";
    frameperf::Scope perfScope(frameperf::Phase::Resource, perfName);
    debug("Load model " + resRef, LogChannel::Graphics);

    auto mdlRes = _resources.find(ResourceId(resRef, ResType::Mdl));
    auto mdxRes = _resources.find(ResourceId(resRef, ResType::Mdx));
    std::shared_ptr<Model> model;

    if (mdlRes && mdxRes) {
        auto mdl = MemoryInputStream(mdlRes->data);
        auto mdx = MemoryInputStream(mdxRes->data);
        auto reader = MdlMdxReader(mdl, mdx, _statistic);
        try {
            reader.load();
            model = reader.model();
            if (!model->superModelName().empty()) {
                auto superModel = get(model->superModelName());
                if (!superModel && model->superModelName() != "null") {
                    renderdiag::report("supermodel", resRef + ">" + model->superModelName(),
                                       "Supermodel " + model->superModelName() + " of " + resRef + " not found");
                }
                model->setSuperModel(std::move(superModel));
            }
            if (resRef.rfind("231tel",0)==0 || resRef.rfind("233tel",0)==0) {
                for (auto &point:floraSites) if(resRef==point.room) {
                    auto trees=resRef=="231tela" ? model : getOptional("231tela");
                    if(trees) plantRoom(resRef,*model,*trees);
                    break;
                }
            }
            model->init();
        } catch (const ValidationException &e) {
            error(str(boost::format("Error loading model %s: %s") % resRef % std::string(e.what())), LogChannel::Graphics);
            renderdiag::report("model", resRef, "Model " + resRef + " failed to load: " + e.what());
        }
    } else if (!mdlRes && reportMissing) {
        renderdiag::report("model", resRef, "Model not found: " + resRef);
    } else {
        renderdiag::report("model", resRef, "Model " + resRef + " has no MDX");
    }

    return model;
}

} // namespace resource

} // namespace reone
