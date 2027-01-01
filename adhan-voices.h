struct AdhanVoice {
    LPCWSTR id, name, arabic, place, placeAr, asset, sha;
    int duration;
    bool fajr;
};

static constexpr AdhanVoice voices[] = {
    {L"aaqib",L"Aaqib Azeez",L"عاقب عزيز",L"Works offline",L"يعمل دون إنترنت",nullptr,L"d230a7fc4a011232edb86b32ff2393fbb397b4b6c5fa6d330d363ab6f7c42cbb",85,false},
    {L"asim",L"Asim Javed",L"عاصم جاويد",L"Friday prayer recording",L"تسجيل صلاة الجمعة",L"adhan-asim.mp3",L"be85275309f4297963efbcd0890f3093de8d01fb91a62db8e662aa347cef168e",196,false},
    {L"adam",L"Adam-synagda",L"Adam-synagda",L"Original recording",L"تسجيل أصلي",L"adhan-adam.mp3",L"d1c1ee8e2c5004feda397f34e20455d9fca242ff4fe3f6fb13f1fa291374a871",153,false},
    {L"andrewler",L"Andrewler",L"Andrewler",L"Original recording",L"تسجيل أصلي",L"adhan-andrewler.mp3",L"75e4235d34e89428da5d4809fb1e2fb3b64dc0fb8ae587b46cc48c273cb3090b",159,false},
    {L"kuala-lumpur",L"Kuala Lumpur",L"كوالالمبور",L"Outside KLCC mosque",L"خارج مسجد كوالالمبور",L"adhan-kuala-lumpur.mp3",L"4f3ff5f84437ffde092e1c829840e571d48dbe9ee461d3921785282342a56899",172,false},
    {L"casablanca",L"Casablanca",L"الدار البيضاء",L"Outside Hassan II Mosque",L"خارج مسجد الحسن الثاني",L"adhan-casablanca.mp3",L"c3bca9d75db06fc997e77ef80bc1c27a37bce0ea4cfb13963a86e38206db7b88",176,false},
    {L"malmo-fajr",L"Besim Azemi",L"بِسيم عازمي",L"Malmö Mosque",L"مسجد مالمو",L"adhan-malmo-fajr.mp3",L"5de35d41499f27e3638eeaa9bddb05a75a363a75fe3158842253bea714419a92",237,true},
};
