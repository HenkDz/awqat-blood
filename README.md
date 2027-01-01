# <img src="docs/images/icon.png" width="40" alt=""> Awqat · أوقات الصلاة

Awqat is an offline prayer-time widget for the Windows 11 taskbar.

<table>
<tr>
<td valign="top">
<img src="docs/images/panel.png" width="360" alt="Arabic dark-mode prayer panel for London showing time since Isha, time until Fajr, the six daily times and the Quran verse">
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

The taskbar shows time since the previous prayer in the first half of the interval, then time until the next prayer. Open the panel to see both at once. You can choose the size of the panel and the in-app reminder card.

![The taskbar widget showing time since Isha, hover, the final 15 minutes before Asr, and time until Fajr, in Arabic dark mode and English light mode](docs/images/taskbar.png)

An early reminder shows the time left and can gently pulse the taskbar. The prayer-time card can encourage you to go to the mosque and show a hadith.

Choose an Adhan in Settings, preview it, and set the volume. Aaqib Azeez, uploaded by Atcovi, works offline. The optional voices are Asim Javed, Adam-synagda, Andrewler, Kuala Lumpur’s KLCC mosque and Fraguando’s recording outside Hassan II Mosque in Casablanca. Fajr can use the Malmö recording by Besim Azemi and Islamic Center Malmö, or a file from your PC. If you have no playable Fajr recording, the card appears silently. [Recording credits and licences](LICENSES.txt).

<img src="docs/images/card.png" width="420" alt="Arabic Asr reminder card with a hadith about praying in congregation and buttons to dismiss or snooze">

## Download

Get **Awqat.exe** from [GitHub Releases](https://github.com/HenkDz/awqat-blood/releases/latest). Save it in a folder you can write to, then choose a city and a calculation method. Compare the times with your local mosque before relying on reminders. Mosques may use different methods or adjustments.

### Privacy and verification

Prayer times, city search, settings and your own audio files stay on your PC. Awqat contacts GitHub for update checks. It downloads an optional voice only when you first choose it to use or preview. It sends the user agent Awqat and no place or settings. GitHub sees your IP address. Downloads are checked with SHA-256. You can update at any time. A manual update stops the Adhan and restores the prayer card silently after restarting.

The independent Adhan JS tests matched all 19 fixtures to the minute, including daylight-saving transitions and polar conditions. Awqat supports Windows 11 and calculates times offline. It is a separate MIT-licensed project inspired by [Khiro95’s Awqat Salaat](https://github.com/Khiro95/Awqat-Salaat). See [sources and credits](SOURCES.md) and [third-party notices](LICENSES.txt).

### Build

In an x64 Visual Studio Developer PowerShell with the Windows SDK, Clang and BLOOD 0.0.30, run `./build.ps1`. It builds `dist/Awqat.exe` with the fonts and notices embedded. For the independent timing tests, run `npm pack adhan@4.4.6`, extract the archive into a scratch folder, then run `node tests.mjs <extracted-package-directory> <scratch-directory>`.

## بالعربية

أداة لشريط المهام في ويندوز 11 تعرض الوقت المنقضي منذ الصلاة السابقة في النصف الأول، ثم الوقت المتبقي للصلاة التالية. تعرض اللوحة الوقتين معًا، ومواقيت اليوم والتاريخ الهجري. اختر أي صلاة في اللوحة لترى سماءها. تعرض بطاقة التذكير المبكر الوقت المتبقي، ويمكن أن يومض شريط المهام بلطف. يمكنك تغيير حجم اللوحة والبطاقة، وتفعيل التذكير بالذهاب إلى المسجد.

نزّل **Awqat.exe** من [صفحة الإصدارات](https://github.com/HenkDz/awqat-blood/releases/latest)، واحفظه في مجلد يمكنك الكتابة فيه. اختر المدينة وطريقة الحساب، ثم قارن المواقيت مع مسجدك قبل الاعتماد على التذكيرات.

يمكنك اختيار صوت الأذان ومعاينته وضبط مستواه. أذان عاقب عزيز مضمّن ويعمل دون إنترنت. للفجر تسجيل خاص أو ملف من جهازك، وتظهر البطاقة بصمت إذا لم يتوفر تسجيل قابل للتشغيل. راجع [مصادر التسجيلات وتراخيصها](LICENSES.txt).

تظل المواقيت والبحث عن المدن والإعدادات وملفاتك الصوتية على جهازك. يتصل Awqat بـ GitHub عند التحقق من التحديثات، ولا ينزّل تسجيلًا إضافيًا إلا عند اختياره للتشغيل أو المعاينة للمرة الأولى. لا يرسل المدينة أو الإعدادات، ويرى GitHub عنوان اتصالك. يتحقق البرنامج من بصمة SHA-256. يمكنك التحديث في أي وقت. يوقف التحديث اليدوي الأذان ويعيد عرض بطاقة الصلاة بصمت بعد إعادة التشغيل.

طابقت المواقيت نتائج Adhan JS إلى الدقيقة في 19 حالة، منها تغيّر التوقيت الصيفي والمناطق القطبية. للبناء، شغّل `./build.ps1` في PowerShell المطوّر لـ Visual Studio بمعمارية x64 مع Windows SDK وClang وBLOOD 0.0.30. ستجد الملف في `dist/Awqat.exe`. المشروع مستقل ومستوحى من Awqat Salaat. راجع [المصادر](SOURCES.md) و[التراخيص](LICENSES.txt).
