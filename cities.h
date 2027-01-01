// Coordinates and alternate names from GeoNames DZ.zip, CC BY 4.0. See GEONAMES.txt.
struct City { LPCWSTR name, ascii, arabic; double latitude, longitude; };
static constexpr City cities[] = {
    {L"Adrar", L"Adrar", L"أدرار", 27.87429, -0.29388}, // GeoNames 2508813
    {L"Aflou", L"Aflou", L"أفلو", 34.11279, 2.10228}, // GeoNames 2508737
    {L"Aïn Defla", L"Ain Defla", L"عين الدفلة", 36.26405, 1.9679}, // GeoNames 2508228
    {L"Aïn Oussera", L"Ain Oussera", L"عين وسارة", 35.45139, 2.90583}, // GeoNames 2507972
    {L"Aïn Temouchent", L"Ain Temouchent", L"عين تموشنت", 35.29749, -1.14037}, // GeoNames 2507901
    {L"Algiers", L"Algiers", L"الجزائر", 36.73225, 3.08746}, // GeoNames 2507480
    {L"Annaba", L"Annaba", L"عنابة", 36.9, 7.76667}, // GeoNames 2506999
    {L"Barika", L"Barika", L"بريكة", 35.38901, 5.36584}, // GeoNames 2505629
    {L"Batna", L"Batna", L"باتنة", 35.55597, 6.17414}, // GeoNames 2505572
    {L"Béchar", L"Bechar", L"بشار", 31.61667, -2.21667}, // GeoNames 2505530
    {L"Béjaïa", L"Bejaia", L"بجاية", 36.75587, 5.08433}, // GeoNames 2505329
    {L"Béni Abbès", L"Beni Abbes", L"بني عباس", 30.13306, -2.16611}, // GeoNames 2504755
    {L"Bir el Ater", L"Bir el Ater", L"بئر العاتر", 34.74488, 8.06024}, // GeoNames 2503878
    {L"Biskra", L"Biskra", L"بسكرة", 34.85038, 5.72805}, // GeoNames 2503826
    {L"Blida", L"Blida", L"البليدة", 36.47004, 2.8277}, // GeoNames 2503769
    {L"Bordj Badji Mokhtar", L"Bordj Badji Mokhtar", L"برج باجي مختار", 21.3292, 0.94791}, // GeoNames 2596771
    {L"Bordj Bou Arreridj", L"Bordj Bou Arreridj", L"برج بوعريريج", 36.07389, 4.76139}, // GeoNames 2503701
    {L"Bou Saâda", L"Bou Saada", L"بوسعادة", 35.20855, 4.17402}, // GeoNames 2502385
    {L"Bouïra", L"Bouira", L"البويرة", 36.37489, 3.902}, // GeoNames 2502958
    {L"Boumerdas", L"Boumerdas", L"بومرداس", 36.76639, 3.47717}, // GeoNames 2474141
    {L"Chlef", L"Chlef", L"الشلف", 36.16525, 1.33452}, // GeoNames 2498611
    {L"Constantine", L"Constantine", L"قسنطينة", 36.365, 6.61472}, // GeoNames 2501152
    {L"Djanet", L"Djanet", L"جانت", 24.55528, 9.485}, // GeoNames 2500275
    {L"Djelfa", L"Djelfa", L"الجلفة", 34.67279, 3.263}, // GeoNames 2500017
    {L"El Abiodh Sidi Cheikh", L"El Abiodh Sidi Cheikh", L"الأبيض سيدي الشيخ", 32.893, 0.54839}, // GeoNames 2498775
    {L"El Aricha", L"El Aricha", L"العريشة", 34.22259, -1.25703}, // GeoNames 2498629
    {L"El Bayadh", L"El Bayadh", L"البيض", 33.68318, 1.01927}, // GeoNames 2498543
    {L"El Kantara", L"El Kantara", L"القنطرة", 35.22024, 5.70585}, // GeoNames 2497979
    {L"El Meghaïer", L"El Meghaier", L"المغير", 33.95139, 5.92222}, // GeoNames 2497655
    {L"El Menia", L"El Menia", L"المنيعة", 30.57556, 2.88417}, // GeoNames 2498305
    {L"El Oued", L"El Oued", L"الوادي", 33.35608, 6.86319}, // GeoNames 2497411
    {L"El Tarf", L"El Tarf", L"الطارف", 36.7672, 8.31377}, // GeoNames 2497323
    {L"Ghardaïa", L"Ghardaia", L"غرداية", 32.49094, 3.67347}, // GeoNames 2496049
    {L"Guelma", L"Guelma", L"قالمة", 36.46214, 7.42608}, // GeoNames 2495662
    {L"Illizi", L"Illizi", L"إليزي", 26.48333, 8.46667}, // GeoNames 2493456
    {L"In Guezzam", L"In Guezzam", L"إن قزام", 19.57361, 5.76806}, // GeoNames 2493273
    {L"In Salah", L"In Salah", L"عين صالح", 27.19678, 2.47913}, // GeoNames 6930641
    {L"Jijel", L"Jijel", L"جيجل", 36.821, 5.76352}, // GeoNames 2492913
    {L"Khenchela", L"Khenchela", L"خنشلة", 35.43583, 7.14333}, // GeoNames 2491889
    {L"Ksar Chellala", L"Ksar Chellala", L"قصر الشلالة", 35.21222, 2.31889}, // GeoNames 2491335
    {L"Ksar el Boukhari", L"Ksar el Boukhari", L"قصر البخاري", 35.88889, 2.74905}, // GeoNames 2491323
    {L"Laghouat", L"Laghouat", L"الأغواط", 33.8, 2.86514}, // GeoNames 2491191
    {L"M'Sila", L"M'Sila", L"المسيلة", 35.70889, 4.53722}, // GeoNames 2486690
    {L"Mascara", L"Mascara", L"معسكر", 35.39664, 0.14027}, // GeoNames 2490098
    {L"Médéa", L"Medea", L"المدية", 36.26417, 2.75393}, // GeoNames 2488835
    {L"Messaad", L"Messaad", L"مسعد", 34.15429, 3.50309}, // GeoNames 2487772
    {L"Mila", L"Mila", L"ميلة", 36.45028, 6.26444}, // GeoNames 2487452
    {L"Mostaganem", L"Mostaganem", L"مستغانم", 35.93115, 0.08918}, // GeoNames 2487134
    {L"Naama", L"Naama", L"النعامة", 33.26667, -0.31667}, // GeoNames 2486523
    {L"Oran", L"Oran", L"وهران", 35.69906, -0.63588}, // GeoNames 2485926
    {L"Ouargla", L"Ouargla", L"ورقلة", 31.94932, 5.32502}, // GeoNames 2485801
    {L"Ouled Djellal", L"Ouled Djellal", L"أولاد جلال", 34.43, 5.06139}, // GeoNames 2484933
    {L"Oum el Bouaghi", L"Oum el Bouaghi", L"أم البواقي", 35.87541, 7.11353}, // GeoNames 2484620
    {L"Relizane", L"Relizane", L"غليزان", 35.73734, 0.55599}, // GeoNames 2483668
    {L"Saïda", L"Saida", L"سعيدة", 34.83033, 0.15171}, // GeoNames 2482572
    {L"Sétif", L"Setif", L"سطيف", 36.19112, 5.41373}, // GeoNames 2481700
    {L"Sidi Bel Abbes", L"Sidi Bel Abbes", L"سيدي بلعباس", 35.18994, -0.63085}, // GeoNames 2481007
    {L"Skikda", L"Skikda", L"سكيكدة", 36.87617, 6.90921}, // GeoNames 2479536
    {L"Souk Ahras", L"Souk Ahras", L"سوق أهراس", 36.28639, 7.95111}, // GeoNames 2479215
    {L"Tamanghasset", L"Tamanghasset", L"تامنراست", 22.785, 5.52278}, // GeoNames 2478216
    {L"Tébessa", L"Tebessa", L"تبسة", 35.40417, 8.12417}, // GeoNames 2477461
    {L"Tiaret", L"Tiaret", L"تيارت", 35.37103, 1.31699}, // GeoNames 2476897
    {L"Timimoun", L"Timimoun", L"تميمون", 29.26417, 0.23583}, // GeoNames 2476403
    {L"Tindouf", L"Tindouf", L"تندوف", 27.67111, -8.14743}, // GeoNames 2476301
    {L"Tipasa", L"Tipasa", L"تيبازة", 36.58972, 2.44889}, // GeoNames 2476028
    {L"Tissemsilt", L"Tissemsilt", L"تسمسيلت", 35.60722, 1.81081}, // GeoNames 2475860
    {L"Tizi Ouzou", L"Tizi Ouzou", L"تيزي وزو", 36.71182, 4.04591}, // GeoNames 2475744
    {L"Tlemcen", L"Tlemcen", L"تلمسان", 34.87833, -1.315}, // GeoNames 2475687
    {L"Touggourt", L"Touggourt", L"تقرت", 33.11083, 6.07}, // GeoNames 2475475
};
static_assert(ARRAYSIZE(cities)==69, "All 69 wilaya capitals must be present");
