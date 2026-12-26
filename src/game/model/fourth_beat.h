#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <istream>
#include <ostream>
#include <string>

// This short campaign owns its alliances and memories. Free-play villages
// never need to change faction, or lose a defeated boss, to play it.
struct FourthBeat {
    enum Step {
        Wake, Needle, Order, Ray, Clash, Scar, Echo, Repeat, Truce,
        Shaft, Stomp, Rattle, Brother, Descent, Workshop, Memory, Door, Record,
        Wheel, Slip, Circuit, Short, Signal, Loop, Choice, Beacon, Silence, Count
    };
    Step step=Wake;
    unsigned memories=0;
    int station=0;
    static constexpr int generator=4;
    static constexpr unsigned complete=(1u<<generator)-1;

    bool exploring() const { return step==Workshop; }
    bool inLab() const { return exploring() || step==Memory; }
    bool ended() const { return step==Beacon || step==Silence; }
    bool visited() const { return (memories & (1u<<station))!=0; }
    int found() const { return std::popcount(memories); }

    struct Line {
        const char* voice;
        const char* words;
        const char* first;
        const char* second=nullptr;
    };

    static constexpr std::array<Line,5> machines{{
        {"1708   GLASKUGEL", "Die Kurbel ist winzig. Sie passt genau in deine Hand. Im Glas steckt ein rotes Haar.",
         "ERINNERUNG LESEN"},
        {"1819   DAMPFPUMPE", "Zwei kurze Stoesse, ein langer. Das Schwungrad hat den gleichen unrunden Gang wie Brummfels.",
         "KOLBEN LOESEN"},
        {"1893   DYNAMO", "Drei leere Halterungen. In der vierten steckt der abgebrochene Handschuh des Marschalls.",
         "STROM ANLEGEN"},
        {"1964   BANDGERAET", "Die Spulen drehen sich verkehrt herum. Eine Stimme zaehlt eure Nummern auf. Eine hoert sich an wie ein Name.",
         "BAND UMDREHEN"},
        {"WERK NULL   REAKTOR", "Vier Leitungen laufen hier zusammen. Jede Maschine birgt ein Stueck eurer gemeinsamen Erinnerung. Sucht die fehlenden Spuren.",
         "ZUR FEHLENDEN SPUR"}
    }};
    static constexpr std::array<Line,4> fragments{{
        {"BLUMENHELD   1708", "Auf dem Glas steht: Versuch 1. Missglueckt. Ich hatte Wurzeln statt Adern. Mutter wollte mich wegwerfen. Dann hielt ich ihren Finger fest.",
         "ZURUECK INS LABOR"},
        {"BRUMMFELS   1819", "Das Rad riss sich los. Ich fing es mit blossen Haenden. Hinter mir schliefen die Kleinen. Darum liess ich es acht Jahre lang nicht los.",
         "ZURUECK INS LABOR"},
        {"MARSCHALL   1893", "Unter dem Blech ist kein Arm. Nur Kupferdraht. Als der Strom ausfiel, habe ich ihn mit meinen Haenden zu euren Betten geleitet.",
         "ZURUECK INS LABOR"},
        {"ELEKTROBIENE   1964", "Ich spielte das Band rueckwaerts. Fuer einen Augenblick hoerte der Befehl auf. Du hast mir in dieser Sekunde einen Namen gegeben. Milla.",
         "ZURUECK INS LABOR"}
    }};

    Line line() const {
        switch (step) {
        case Wake: return {"DER VIERTE SCHLAG   PROLOG",
            "Erde im Mund. Ein Faden quer durch die Brust. Du weisst weder deinen Namen noch, warum du an die Scheibe klopfst. Zweimal kurz. Einmal lang.",
            "ANS GLAS LAUSCHEN"};
        case Needle: return {"ELEKTROBIENE",
            "Meine Fluegel sind falsch herum angenaeht. Wenn ich vorwaerts fliege, sehe ich gestern. Da hast du noch im Glas geschlafen.",
            "WER HAT UNS GEMACHT?"};
        case Order: return {"DUNKLER MARSCHALL",
            "Halte still, Bluete. Die Stimme in meinem Helm verspricht mir eine Erinnerung fuer jedes Herz, das ich ihr bringe. Mir fehlt nur noch deins.",
            "UEBER DEN STRAHL SPRINGEN","ZUERST ANGREIFEN"};
        case Ray: return {"BLUMENHELD",
            "Der Strahl schneidet durch das Glas. Ich kenne den Geruch. Heisses Eisen, Rosenwasser. Eine Frau faedelt eine Nadel ein.",
            "GEGENANGRIFF"};
        case Clash: return {"DUNKLER MARSCHALL",
            "Der Schnitt ist an meiner Schulter, Bluete. Warum blutest du?",
            "DIE NAHT ANSEHEN"};
        case Scar: return {"ERINNERUNG   EIN KINDERZIMMER",
            "Vier Koerbe. Auf der Akte steht MISSLUNGEN. Die Frau zieht einen roten Faden durch jede Brust. Sie nennt uns ihre Kinder.",
            "DIE KLINGE SENKEN"};
        case Echo: return {"BLUMENHELD",
            "Der Marschall hebt die Faust. Gegen seinen Willen trommeln die Finger auf dem Harnisch. Zweimal kurz. Einmal lang. Dann wartet er.",
            "EINMAL ANTWORTEN","WEITERKAEMPFEN"};
        case Repeat: return {"ERINNERUNG   EINE NACHT",
            "Mit jedem Hieb fehlt mir ein Stueck von gestern. Ich liege wieder im Korb. Nebenan weint jemand. Wie habe ich ihm damals gesagt, dass ich da bin?",
            "NOCH EINMAL LAUSCHEN"};
        case Truce: return {"DUNKLER MARSCHALL",
            "Da ist er. Der vierte Schlag. Jede Nacht habe ich auf dich gewartet, kleiner Bruder. Unter dem Schacht sitzt der Draht, der uns aufeinander hetzt.",
            "DEM BRUDER FOLGEN"};
        case Shaft: return {"BRUMMFELS",
            "ZUTRITT VERBOTEN. Die Worte kommen aus seinem Bauch. Auf der Innenseite seiner Faust steht in krakeliger Schrift: Bitte weckt mich.",
            "ZUM KORB LAUFEN"};
        case Stomp: return {"DUNKLER MARSCHALL",
            "Vorsicht! Sein Fuss zerdrueckt die Schienen. Beim naechsten Schritt kracht der Korb in die Tiefe. Er hoert uns nicht.",
            "AUF DIE SCHIENE KLOPFEN","MIT DER KLINGE SCHLAGEN"};
        case Rattle: return {"BLUMENHELD",
            "Die Klinge bricht am Stein. Ein Splitter faellt auf die Schiene. Brummfels stockt. Das Metall hat den Ton bis in seinen Fuss getragen.",
            "DEN VIERTEN SCHLAG KLOPFEN"};
        case Brother: return {"BRUMMFELS",
            "Vier. Jetzt sind wir wieder vier. Mein Herz ist ein Kolben, der manchmal einen Schlag vergisst. Koennt ihr beim Zaehlen helfen?",
            "ZUSAMMEN ABSTEIGEN"};
        case Descent: return {"FOERDERKORB   3 200 METER TIEFE",
            "Je tiefer ihr fahrt, desto juenger werden die Maschinen. Ein Kabel aus jedem Dorf. Alle enden hier. Werk Null, das Labor im Erdinneren.",
            "DAS LABOR BETRETEN"};
        case Workshop:
            if (station==generator && memories==complete)
                return {"WERK NULL   REAKTOR","Vier Leitungen, vier Erinnerungen. Der Generator oeffnet sich. Drinnen schlaegt ein Herz.", "KERN OEFFNEN"};
            return machines[station];
        case Memory: return fragments[station];
        case Door: return {"DR. IDA KERN   LETZTE AUFNAHME",
            "Ich hatte ein Herz und vier Kinder ohne Puls. Ich teilte den Strom. Erst spaeter merkte ich, dass jetzt jedes von euch den Schmerz der anderen spuerte.",
            "WEITERHOEREN"};
        case Record: return {"DR. IDA KERN   LETZTE AUFNAHME",
            "Jedes Mal, wenn eines von euch fortlief, gab ich der Maschine denselben Befehl. Bring mein Kind heim. Erst heute sah ich, was sie mir brachte. Nur das Herz.",
            "DEN BEFEHL LOESCHEN"};
        case Wheel: return {"REAKTOR   SCHWUNGRAD",
            "Das Band rast. Eine Stimme befiehlt dir, deine Geschwister zu toeten. Ihr muesst das Rad festhalten, bevor ihr den Befehl loeschen koennt.",
            "MARSCHALL","BRUMMFELS"};
        case Slip: return {"MARSCHALL",
            "Meine Haende biegen sich wie Draht! Wer von uns hat dieses Rad schon einmal jahrelang gehalten?",
            "NOCH EIN VERSUCH"};
        case Circuit: return {"REAKTOR   STROMKREIS",
            "Brummfels stemmt sich gegen die Speichen. Die Lichter gehen aus. Wer kann den Strom mit blossen Haenden ueber die Luecke leiten?",
            "MARSCHALL","BLUMENHELD"};
        case Short: return {"BLUMENHELD",
            "Meine Wurzeln leiten den Strom direkt in den Boden. Wir brauchen die Kupferdraehte unter der Ruestung.",
            "NOCH EIN VERSUCH"};
        case Signal: return {"REAKTOR   STEUERBAND",
            "Licht! Der Marschall haelt die Kontakte zusammen. Auf dem Band hoerst du den ersten Befehl. Milla wartet auf dein Zeichen.",
            "BAND VORWAERTS","BAND RUECKWAERTS"};
        case Loop: return {"MILLA",
            "Er hebt wieder die Faust. Halt! Wir muessen das Band vom Ende her aufrollen.",
            "NOCH EIN VERSUCH"};
        case Choice: return {"BLUMENHELD",
            "Endlich Stille. Meine Wurzeln reichen bis zum Kabel. Ich kann unseren Gruss zu allen Doerfern senden. Oder die Leitung kappen. Dann sind auch die alten Stimmen fort.",
            "VIER SCHLAEGE SENDEN","LEITUNG TRENNEN"};
        case Beacon: return {"ENDE   DAS ECHO",
            "Drei Schlaege. Du gibst den vierten dazu. Lange geschieht nichts. Dann klopft es unter jedem Haus in Morgenhain. Milla fluestert: Wir brauchen mehr Koerbe.",
            "ZUM MENUE","NEU BEGINNEN"};
        case Silence: return {"ENDE   DER ERSTE MORGEN",
            "Das Band verstummt. Ihr vier atmet weiter. Als die Sonne aufgeht, fragt der Marschall nach deinem Namen. Du denkst kurz nach. Diesmal darfst du ihn dir aussuchen.",
            "ZUM MENUE","NEU BEGINNEN"};
        default: return {};
        }
    }

    void choose(int option) {
        if (exploring()) {
            if (option!=1) station=std::clamp(station+option-1,0,generator);
            else if (station<generator) {
                memories|=1u<<station;
                step=Memory;
            } else if (memories==complete) step=Door;
            else {
                station=0;
                while (visited()) ++station;
            }
            return;
        }
        switch (step) {
        case Order: step=option ? Clash : Ray; break;
        case Echo: step=option ? Repeat : Truce; break;
        case Repeat: step=Echo; break;
        case Stomp: step=option ? Rattle : Brother; break;
        case Memory: step=Workshop; break;
        case Wheel: step=option ? Circuit : Slip; break;
        case Slip: step=Wheel; break;
        case Circuit: step=option ? Short : Signal; break;
        case Short: step=Circuit; break;
        case Signal: step=option ? Choice : Loop; break;
        case Loop: step=Signal; break;
        case Choice: step=option ? Silence : Beacon; break;
        case Beacon: case Silence: if (option) *this={}; break;
        default: step=Step(step+1); break;
        }
    }

    void write(std::ostream& out) const {
        out<<"PULSE1 "<<step<<' '<<station<<' '<<memories<<'\n';
    }

    bool read(std::istream& in) {
        std::string tag;
        int next,place;
        unsigned bits;
        if (!(in>>tag>>next>>place>>bits) || tag!="PULSE1" || next<Wake || next>=Count ||
            bits>complete || place<0 || place>generator) return false;
        if (next<Workshop && (bits || place)) return false;
        if (next==Memory && !(bits & (1u<<place))) return false;
        if (next>=Door && (bits!=complete || place!=generator)) return false;
        *this={Step(next),bits,place};
        return true;
    }
};
