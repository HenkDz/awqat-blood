// Imported from the supplied, cross-checked hadith.json fixture.
enum class HadithUse { General, DawnNight, Friday };
struct Hadith { LPCWSTR arabic, english, sourceAr, sourceEn; HadithUse use; };
static constexpr Hadith hadiths[] = {
    {L"صَلاَةُ الْجَمَاعَةِ تَفْضُلُ صَلاَةَ الْفَذِّ بِسَبْعٍ وَعِشْرِينَ دَرَجَةً", L"\"The prayer in congregation is twenty seven times superior to the prayer offered by person alone.\"", L"صحيح البخاري 645", L"Sahih al-Bukhari 645", HadithUse::General},
    {L"مَنْ غَدَا إِلَى الْمَسْجِدِ وَرَاحَ أَعَدَّ اللَّهُ لَهُ نُزُلَهُ مِنَ الْجَنَّةِ كُلَّمَا غَدَا أَوْ رَاحَ", L"", L"صحيح البخاري 662", L"Sahih al-Bukhari 662", HadithUse::General},
    {L"صَلاَةُ الْجَمَاعَةِ أَفْضَلُ مِنْ صَلاَةِ الْفَذِّ بِسَبْعٍ وَعِشْرِينَ دَرَجَةً", L"Prayer said in a congregation is twenty-seven degrees more excellent than prayer said by a single person.", L"صحيح مسلم 650", L"Sahih Muslim 650", HadithUse::General},
    {L"مَنْ صَلَّى الْعِشَاءَ فِي جَمَاعَةٍ فَكَأَنَّمَا قَامَ نِصْفَ اللَّيْلِ وَمَنْ صَلَّى الصُّبْحَ فِي جَمَاعَةٍ فَكَأَنَّمَا صَلَّى اللَّيْلَ كُلَّهُ", L"", L"صحيح مسلم 656", L"Sahih Muslim 656", HadithUse::DawnNight},
    {L"خَيْرُ يَوْمٍ طَلَعَتْ عَلَيْهِ الشَّمْسُ يَوْمُ الْجُمُعَةِ", L"", L"صحيح مسلم 854", L"Sahih Muslim 854", HadithUse::Friday},
};
