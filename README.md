# Awqat

<img src="docs/images/icon.png" width="48" alt="Awqat">

![Prayer panel in Arabic](docs/images/panel.png) ![Settings in Arabic](docs/images/settings.png) ![Asr reminder in Arabic](docs/images/card.png)

Awqat is a Windows 11 taskbar widget for prayer times. It shows the next prayer, today’s times and the Hijri date. It works in Arabic and English. Optional reminders can suggest going to the mosque.

Download **Awqat.exe** from [GitHub Releases](https://github.com/HenkDz/awqat-blood/releases/latest). Save it in a folder you can write to and open it. Choose a city and a calculation method. Compare the results with your local mosque before relying on the reminders. Mosque timetables can use different methods and adjustments.

Calculations, city search and settings stay on the PC. In About, you can check for updates or opt in to one check per day. Updates contact GitHub only, use the user agent Awqat and send no place or settings. GitHub sees your IP address. Downloads require a click. Awqat checks both the published SHA-256 and the release asset digest. It defers restarts from 15 minutes before to 30 minutes after a prayer. The candidate must start successfully before it can replace the old file.

The independent Adhan JS checks cover 19 cases, including daylight-saving transitions and polar conditions. The maximum difference in those fixtures was 0 minutes. Windows 10 and online calculation services are outside the project’s scope.

Awqat is a separate MIT-licensed project inspired by [Khiro95’s Awqat Salaat](https://github.com/Khiro95/Awqat-Salaat). See [sources and credits](SOURCES.md) and [third-party notices](LICENSES.txt).

## Build

Open an x64 Visual Studio Developer PowerShell with the Windows SDK, Clang and BLOOD 0.0.30 on PATH. Run:

```powershell
./build.ps1
```

The executable is in `dist/Awqat.exe`. The bundled fonts and notices are embedded. For the independent tests, run `npm pack adhan@4.4.6`, extract the archive into a scratch folder, and run `node tests.mjs <extracted-package-directory> <scratch-directory>`.

# أوقات الصلاة

أداة لشريط المهام في ويندوز 11. تعرض الصلاة التالية ومواقيت اليوم والتاريخ الهجري، بالعربية والإنجليزية. يمكنك تفعيل التذكير بالذهاب إلى المسجد.

نزّل **Awqat.exe** من [صفحة الإصدارات](https://github.com/HenkDz/awqat-blood/releases/latest). احفظه في مجلد يمكنك الكتابة فيه، ثم اختر المدينة وطريقة الحساب. قارن المواقيت مع مسجدك قبل الاعتماد على التنبيهات، فقد تختلف طريقة الحساب أو التعديلات.

تُحسب المواقيت ويُبحث عن المدن على جهازك. من صفحة «حول» يمكنك طلب التحقق من التحديثات أو تفعيل التحقق اليومي. يتصل التحديث بـ GitHub فقط باسم Awqat، ولا يرسل المدينة أو الإعدادات. يرى GitHub عنوان اتصالك. لا يبدأ التنزيل إلا باختيارك، ويتحقق البرنامج من بصمة SHA-256 قبل التثبيت. يؤجَّل التشغيل من 15 دقيقة قبل الصلاة إلى 30 دقيقة بعدها.

طابقت الاختبارات المستقلة لـ Adhan JS المواقيت في 19 حالة، منها تغيير التوقيت الصيفي والمناطق القطبية. البرنامج مخصص لويندوز 11 ويعمل دون خدمات حساب عبر الإنترنت.

للبناء، افتح PowerShell المطور لـ Visual Studio بمعمارية x64 مع Windows SDK وClang وBLOOD 0.0.30. شغّل `./build.ps1` وستجد الملف في `dist/Awqat.exe`. هذا مشروع مستقل مستوحى من Awqat Salaat. راجع [المصادر والتراخيص](SOURCES.md).
