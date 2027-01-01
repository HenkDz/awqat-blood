# <img src="docs/images/icon.png" width="40" alt=""> Awqat · أوقات الصلاة

Awqat is an offline prayer-time widget for the Windows 11 taskbar.

<table>
<tr>
<td valign="top">
<img src="docs/images/panel.png" width="360" alt="Arabic dark-mode prayer panel for London, with the current sun position, the next prayer, six daily times and the Quran verse">
</td>
<td valign="top">
<img src="docs/images/choose-prayer.webp" width="360" alt="Animated Arabic prayer panel: the sun travels toward Maghrib as the sky warms, then returns to the current time">
<br><br>
<img src="docs/images/settings.png" width="360" alt="English light-mode settings with London, the calculation method, and a preview of today's times">
</td>
</tr>
</table>

### From Fajr to Isha

Select a prayer in the panel to see its sky. The curve follows the sun’s height, and a small marker shows where it is now.

![Six prayer skies in order: Fajr, sunrise, Dhuhr, Asr, Maghrib and Isha](docs/images/skies.png)

The taskbar shows the next prayer, its time and a countdown. You can choose the size of the panel and the in-app reminder card.

![The taskbar widget at rest, on hover, in the final 15 minutes and at night, in Arabic dark mode and English light mode](docs/images/taskbar.png)

An early reminder shows the time left and can gently pulse the taskbar. The prayer-time card can encourage you to go to the mosque and show a hadith.

<img src="docs/images/card.png" width="420" alt="Arabic Asr reminder card with a hadith about praying in congregation and buttons to dismiss or snooze">

## Download

Get **Awqat.exe** from [GitHub Releases](https://github.com/HenkDz/awqat-blood/releases/latest). Save it in a folder you can write to, then choose a city and a calculation method. Compare the times with your local mosque before relying on reminders. Mosques may use different methods or adjustments.

### Privacy and verification

Prayer times, city search and settings stay on your PC. If you check for updates in About or turn on daily checks, Awqat contacts GitHub only. It sends the user agent Awqat and no place or settings. GitHub sees your IP address. Downloads require a click and are checked against the published SHA-256 and asset digest. Restart is deferred from 15 minutes before to 30 minutes after a prayer.

The independent Adhan JS tests matched all 19 fixtures to the minute, including daylight-saving transitions and polar conditions. Awqat supports Windows 11 and calculates times offline. It is a separate MIT-licensed project inspired by [Khiro95’s Awqat Salaat](https://github.com/Khiro95/Awqat-Salaat). See [sources and credits](SOURCES.md) and [third-party notices](LICENSES.txt).

### Build

In an x64 Visual Studio Developer PowerShell with the Windows SDK, Clang and BLOOD 0.0.30, run `./build.ps1`. It builds `dist/Awqat.exe` with the fonts and notices embedded. For the independent timing tests, run `npm pack adhan@4.4.6`, extract the archive into a scratch folder, then run `node tests.mjs <extracted-package-directory> <scratch-directory>`.

## بالعربية

أداة لشريط المهام في ويندوز 11 تعرض الصلاة التالية، والوقت المتبقي، ومواقيت اليوم والتاريخ الهجري. اختر أي صلاة في اللوحة لترى سماءها. تعرض بطاقة التذكير المبكر الوقت المتبقي، ويمكن أن يومض شريط المهام بلطف. يمكنك تغيير حجم اللوحة والبطاقة، وتفعيل التذكير بالذهاب إلى المسجد.

نزّل **Awqat.exe** من [صفحة الإصدارات](https://github.com/HenkDz/awqat-blood/releases/latest)، واحفظه في مجلد يمكنك الكتابة فيه. اختر المدينة وطريقة الحساب، ثم قارن المواقيت مع مسجدك قبل الاعتماد على التذكيرات.

تُحسب المواقيت ويُبحث عن المدن على جهازك. عند طلب التحديث من صفحة «حول» أو تفعيل التحقق اليومي، يتصل البرنامج بـ GitHub فقط باسم Awqat، ولا يرسل المدينة أو الإعدادات. يرى GitHub عنوان اتصالك. يبدأ التنزيل باختيارك، ويتحقق البرنامج من بصمة SHA-256 قبل التثبيت. يُؤجّل التشغيل من 15 دقيقة قبل الصلاة إلى 30 دقيقة بعدها.

طابقت المواقيت نتائج Adhan JS إلى الدقيقة في 19 حالة، منها تغيّر التوقيت الصيفي والمناطق القطبية. للبناء، شغّل `./build.ps1` في PowerShell المطوّر لـ Visual Studio بمعمارية x64 مع Windows SDK وClang وBLOOD 0.0.30. ستجد الملف في `dist/Awqat.exe`. المشروع مستقل ومستوحى من Awqat Salaat. راجع [المصادر](SOURCES.md) و[التراخيص](LICENSES.txt).
