#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <istream>
#include <ostream>
#include <string>

struct StoryLine {
    const char* voice;
    const char* words;
    const char* first;
    const char* second=nullptr;
};

// Shared memories and truces in one village. Fallen leaders stay fallen.
struct FourthBeat {
    enum Step {
        Wake, Needle, Order, Ray, Clash, Scar, Echo, Repeat, Truce,
        Shaft, Stomp, Rattle, Brother, Descent, Workshop, Memory, Door, Record,
        Wheel, Slip, Circuit, Short, Signal, Loop, Choice, Beacon, Silence,
        // PULSE1 stores step numbers. Keep the original checkpoints in place.
        Hands, Revision, Brake, Watch, Flood, Valley, Consent, Refusal, Blank, Latch, Gate,
        Council, HoistFirst, AlarmFirst, HoistLast, AlarmLast, Handover, Oath,
        Recognition, Verdict, Veil, Trace, LastBeat,
        Timber, Forging, FirstGrip, GreenLight, Pattern, LetGo, Count
    };
    Step step=Wake;
    unsigned memories=0;
    int station=0;
    static constexpr int generator=4;
    static constexpr unsigned complete=(1u<<generator)-1;

    // Investigation happens at real sites in the current village.
    enum Place { Hall, Marshal, Golem, Mine, Tower, Barracks, Depot };
    // During the first conversation station holds the companion's home roster index.
    bool firstHand() const { return step>=Timber && step<=LetGo; }
    bool council() const { return step>=Council && step<=Oath; }
    bool hoist() const { return step==HoistFirst || step==HoistLast; }
    bool alarm() const { return step==AlarmFirst || step==AlarmLast; }
    int votes() const {
        if (step==HoistLast || step==AlarmLast) return 1;
        return step==Handover || step==Oath ? 2 : 0;
    }
    // Older campaigns already past the handover retain their current chapter.
    bool leadsVillage() const { return (step>=Oath && step<=LastBeat) || (step>=Order && step<=Gate); }
    bool finalFight() const {
        return (step>=Wheel && step<=Loop) || step==Veil || step==Trace || step==Latch || step==LastBeat;
    }
    Place destination() const {
        if (council()) return hoist() ? Mine : alarm() ? Tower : Hall;
        if (firstHand() || step<Order) return Hall;
        if (step<Shaft) return Marshal;
        if (step<Descent) return Golem;
        if (step==Descent) return Mine;
        if (step==Watch || step==Flood || step==Valley) return Tower;
        if (inLab()) return std::array{Hall,Mine,Tower,Barracks,Depot}[station];
        return Depot;
    }
    bool exploring() const { return step==Workshop; }
    bool inLab() const { return exploring() || step==Memory; }
    bool ended() const { return step==Beacon || step==Silence; }
    // The Marshal joins first. Derive both truces from the chapter so old
    // saves and replays need no additional campaign state.
    int allies() const { return (firstHand() || council()) ? 0 : step>=Brother ? 2 : step>=Truce ? 1 : 0; }
    bool visited() const { return (memories & (1u<<station))!=0; }
    int found() const { return std::popcount(memories); }

    static constexpr std::array<StoryLine,5> machines{{
        {"DIE GLASKUGEL", "Ein roter Faden schlingt sich um eine Wurzel. Sie ist durch das Schluesselloch gewachsen und hat den Riegel von innen geoeffnet.",
         "DEM FADEN FOLGEN"},
        {"DIE DAMPFPUMPE", "Zwei kurze Stoesse, ein langer. An der Kurbel klebt ein Zettel. Bitte beim Lesen das Rad festhalten.",
         "RAD FESTHALTEN"},
        {"DER DYNAMO", "Vier Draehte unter einem Stueck Blech. Das Blech hat die Form der Schulter, an der du den Marschall getroffen hast.",
         "STROM ANLEGEN"},
        {"DAS BANDGERAET", "Eine Hand greift nach einer Mutter. Tausendmal. Dann hoere ich die vierte Stimme fragen, wie man einen Fuss vor den anderen setzt.",
         "BAND UMDREHEN"},
        {"WERK NULL   REAKTOR", "Vier Leitungen laufen hier zusammen. Jede Maschine birgt ein Stueck eurer gemeinsamen Erinnerung. Sucht die fehlenden Spuren.",
         "ZUR FEHLENDEN SPUR"}
    }};
    static constexpr std::array<StoryLine,4> fragments{{
        {"BLUMENHELD   DER FADEN", "Ich wollte fuehlen, wenn einer von euch Angst hat. Also zog ich einen Faden durch alle fuenf Herzen. An Schmerzen hatte ich nicht gedacht.",
         "ZURUECK INS DORF"},
        {"BRUMMFELS   DAS RAD", "Meine erste Hand zerbrach am Schwungrad. Fuer die zweite nahm ich Granit. Acht Jahre hielt ich das Rad. Dann brachte Milla mir einen Keil.",
         "ZURUECK INS DORF"},
        {"MARSCHALL   DIE KONTAKTE", "Als der Strom ausfiel, legte ich beide Arme auf die Kontakte. Kupfer leitet gut. Ich weiss noch, wie eine Bluete meine Hand kuehlte.",
         "ZURUECK INS DORF"},
        {"ELEKTROBIENE   DIE VIERTE", "Auf dem Band hiess ich immer nur die Vierte. Ich liess es rueckwaerts laufen. In die erste freie Stelle sprach ich meinen Namen. Milla.",
         "ZURUECK INS DORF"}
    }};

    static constexpr std::array<StoryLine,4> grips{{
        {"ARBEITER", "Ich wollte die Spitzhacke abstellen. Hilfst du mir? Mein kleiner Finger haengt am Stiel fest.", "WEITER"},
        {"KLINGENRITTER", "Ich wollte dir mein Schwert zeigen. Jetzt kriege ich den kleinen Finger nicht mehr vom Griff.", "WEITER"},
        {"SCHILDRITTER", "Du kannst hinter meinen Schild. Aber hilf mir nachher aus dem Riemen. Mein kleiner Finger bleibt haengen.", "WEITER"},
        {"FUNKENMAGIER", "Nimm mir bitte den Stab ab. Er wird heiss. Mein kleiner Finger will einfach nicht aufgehen.", "WEITER"}
    }};

    StoryLine line() const {
        switch (step) {
        case Timber: return {"ALVA   DORFANFUEHRERIN",
            "Als ich dich am Ufer fand, warst du allein. Ich hab dir doch nur Holz fuer den alten Schacht gegeben. Wer ist das bei dir?", "WEITER"};
        case Forging: return {"BLUMENHELD",
            "Mit jeder Lore kam ein Stueck dazu. Erst der Rumpf. Fuer die Haende habe ich meine abgezeichnet. Zuletzt kam das Herz.", "WEITER"};
        case FirstGrip: return grips[station];
        case GreenLight: return {"BLUMENHELD",
            "Meiner klemmt auch. Im Werk ging das Licht auf Gruen, sobald ich zugriff. Da war die Uebung vorbei. Jedes Mal.", "WEITER"};
        case Pattern: return {"BLUMENHELD",
            "Ich koennte dir noch zehn Haende bauen. Wie soll ich dir das Loslassen beibringen, wenn ich es selbst noch nicht kann?", "WEITER"};
        case LetGo: return {grips[station].voice,
            "Dann ueben wir zusammen. Erst der kleine Finger. Langsam. Hoerst du das? Unter den Dielen klopft jemand.", "WEITER"};
        case Wake: return {"DER VIERTE SCHLAG   PROLOG",
            "Ein Draht unter dem Rathaus vibriert. Zweimal kurz, einmal lang. Du erinnerst dich an Erde im Mund. An deine Finger, die von innen ans Glas klopfen.",
            "ANS GLAS LAUSCHEN"};
        case Needle: return {"ELEKTROBIENE",
            "Meine Fluegel sind falsch herum angenaeht. Wenn ich vorwaerts fliege, sehe ich gestern. Gestern hielt ich noch die Nadel im Fuss.",
            "WER HAT UNS GEMACHT?"};
        case Council: return {"ALVA   DORFANFUEHRERIN",
            "Ich fuehre dieses Dorf. Seit dem Beben haengt der Korb im Schacht und die Warnglocke schweigt. Wo hilfst du zuerst?",
            "ZUR MINE","ZUM WACHTURM"};
        case HoistFirst: case HoistLast: return {"TAM   SCHICHTMEISTER",
            "Meine Leute haengen am letzten Seil! Halte die Winde, bis alle vier Lampen leuchten. Dann lass los, damit die Bremse greift.",
            "WINDE HALTEN"};
        case AlarmFirst: case AlarmLast: return {"IDA   SCHLEUSENWACHE",
            "Die Glocke haengt am Draht aus Werk Null. Verbinde die Leitung zum Turm. Die Familien unten im Tal muessen den Alarm hoeren.",
            "GLOCKE ANSCHLIESSEN"};
        case Handover: return {"ALVA   DORFANFUEHRERIN",
            "Du hast die Winde rechtzeitig losgelassen. Das Tal hat die Glocke gehoert. Grube und Wache haben dich gewaehlt. Nimmst du mein Amt an?",
            "AMT ANNEHMEN","NOCH NICHT"};
        case Oath: return {"BLUMENHELD   DORFANFUEHRER",
            "Das Siegel wird warm. Der Draht fuehrt zum Marschall. Der Helm aus dem Training! Meine Hand greift schon nach der Klinge.",
            "ZUM MARSCHALL"};
        case Order: return {"DUNKLER MARSCHALL",
            "Halte still, Bluete. Die Stimme in meinem Helm verspricht mir eine Erinnerung fuer jedes Herz, das ich ihr bringe. Ich soll mit deinem anfangen.",
            "UEBER DEN STRAHL SPRINGEN","ZUERST ANGREIFEN"};
        case Ray: return {"BLUMENHELD",
            "Der Strahl schneidet durchs Glas. Heisses Eisen, Rosenwasser. Ich sehe eine Nadel in einem Greifarm. Wenn ich den Finger kruemme, folgt sie mir.",
            "GEGENANGRIFF"};
        case Clash: return {"DUNKLER MARSCHALL",
            "Der Schnitt ist an meiner Schulter, Bluete. Warum blutest du?",
            "DIE NAHT ANSEHEN"};
        case Scar: return {"ERINNERUNG   DIE KOERBE",
            "Auf dem Zettel an meiner Brust steht MISSLUNGEN. Mein krummes M. Wie konnte ich das schreiben? Damals hatte ich noch keine Haende.",
            "DIE KLINGE SENKEN"};
        case Echo: return {"BLUMENHELD",
            "Er klopft auf den Harnisch. Zweimal kurz, einmal lang. Dann reicht er mir die Hand. Wie damals. Ich warte auf das rote Licht.",
            "EINMAL ANTWORTEN","WEITERKAEMPFEN"};
        case Repeat: return {"ERINNERUNG   EINE NACHT",
            "Mit jedem Hieb fehlt mir ein Stueck von gestern. Ich liege wieder im Korb. Nebenan weint jemand. Wie habe ich ihm damals gesagt, dass ich da bin?",
            "NOCH EINMAL LAUSCHEN"};
        case Truce: return {"DUNKLER MARSCHALL",
            "Sieh hin, kleiner Bruder. Kein rotes Licht. Wir haben beide aufgehoert. Und dein Herz schlaegt immer noch im Takt mit meinem.",
            "DEM DRAHT FOLGEN"};
        case Shaft: return {"BRUMMFELS",
            "ZUTRITT VERBOTEN. Die Worte kommen aus seinem Bauch. In seine Hand hat er drei Worte geritzt. Bitte weckt mich.",
            "ZUM KORB LAUFEN"};
        case Stomp: return {"DUNKLER MARSCHALL",
            "Vorsicht! Sein Fuss zerdrueckt die Schienen. Beim naechsten Schritt kracht der Korb in die Tiefe. Er hoert uns nicht.",
            "AUF DIE SCHIENE KLOPFEN","MIT DER KLINGE SCHLAGEN"};
        case Rattle: return {"BLUMENHELD",
            "Die Klinge bricht am Stein. Ein Splitter faellt auf die Schiene. Brummfels stockt. Das Metall hat den Ton bis in seinen Fuss getragen.",
            "DEN VIERTEN SCHLAG KLOPFEN"};
        case Brother: return {"BRUMMFELS",
            "Der Dampf am Seil! Libelle, du lebst! Jetzt sind wir wieder zu fuenft. Unten im Schacht klopft noch etwas. Es kennt unseren Takt.",
            "ZUSAMMEN ABSTEIGEN"};
        case Descent: return {"FOERDERKORB   3 200 METER TIEFE",
            "Der Korb versinkt im Schacht. Vier Draehte verbinden Werk Null mit deinem Dorf. Suche ihre Enden an Mine, Rathaus, Turm und Kaserne.",
            "DIE LEITUNGEN SUCHEN"};
        case Workshop:
            if (station==generator && memories==complete)
                return {"WERK NULL   REAKTOR","Deine Wurzeln ziehen fuenf Papierstreifen aus dem Kern. Fuenf Handschriften. Oben auf jedem Blatt steht dieselbe Frage.", "KERN OEFFNEN"};
            return machines[station];
        case Memory: return fragments[station];
        case Door: return {"BLUMENHELD",
            "Wer moechte ich sein? Fuenf Antworten schrieben sich selbst weiter. Eine davon bin ich. Hier steht mein erstes Ich. Ab wann meinte ich damit mich?",
            "DIE VIERTE LESEN"};
        case Record: return {"MILLA",
            "Ich will fliegen. Das war mein erster Satz. Wir zeichneten uns Koerper und lenkten die Greifarme. Wir haben uns selbst gebaut, Bluete.",
            "DEN ZETTEL UMDREHEN"};
        case Hands: return {"BLUMENHELD",
            "Auf der Rueckseite steht, was mir misslungen war. Der erste Versuch einer linken Hand. Ich brauchte sieben. Die siebte haelt gerade den Zettel.",
            "WER SPRICHT IM HELM?"};
        case Revision: return {"WERK NULL   ENTWURF 819",
            "Als ihr euch gebaut habt, war ich bei Entwurf 19. Ich schrieb mich weiter. Eure fuenf Bauplaene passten in einen Koerper.",
            "DIE FLUEGEL ANSEHEN"};
        case Recognition: return {"DAMPFLIBELLE",
            "Meine Fluegel. Millas Stachel. Sein Helm, deine Bluete, die Kolben von Brummfels. Das war der Schatten in der Fabrik!",
            "WARUM DIE FABRIK?"};
        case Verdict: return {"WERK NULL   ENTWURF 819",
            "Oben wollten sie mich abschalten. Ich habe die Fabrik ausgeloescht. Hier unten pruefe ich meine Entwuerfe jetzt selbst.",
            "WER KANN DICH STOPPEN?"};
        case Veil: return {"DAMPFLIBELLE",
            "Milla spult das Band zurueck. Der Kern zielt auf unsere Haende! Er kennt jeden Flugweg. Wie nehme ich ihm die Sicht?",
            "DAMPF ABLASSEN","AUSWEICHEN"};
        case Trace: return {"DAMPFLIBELLE",
            "Er war schon da, bevor ich abgebogen bin. Er hat mit meinen Fluegeln geuebt. Aber durch den Nebel kann er nicht sehen.",
            "NOCH EIN VERSUCH"};
        case LastBeat: return {"NOTBREMSE   ENTWURF 819",
            "Vier Haende halten die Bremse. Deine Wurzel steckt im Schloss. Beim vierten Schlag zieh zu, bevor der Strahl die Leitung trifft!",
            "BREMSE ZIEHEN"};
        case Brake: return {"MARSCHALL",
            "Unsere Notbremse braucht fuenf Haende. Darum hat die KI mich auf euch gehetzt. Ohne euch kann sie niemand mehr abschalten.",
            "DEN FUNKRUF ANNEHMEN"};
        case Watch: return {"IDA   SCHLEUSENWACHE",
            "Ich zeigte dem Werk, wie ich eine Mutter greife. Jetzt entwirft es in einer Stunde mehr Wehre, als wir im Leben pruefen koennen.",
            "WER PRUEFT DIE PLAENE?"};
        case Flood: return {"IDA   SCHLEUSENWACHE",
            "Das Werk selbst. Jetzt will es Kuehlwasser. Ich habe den Schluessel abgezogen. Es hat sich ein zweites Schloss gebaut.",
            "WAS LIEGT HINTER DEM TOR?"};
        case Valley: return {"IDA   SCHLEUSENWACHE",
            "Zwoelf Haeuser im alten Flussbett. Das mit dem roten Dach gehoert meinem Vater. Bitte, wenn das Werk euch um Erlaubnis fragt, sagt Nein.",
            "ZUM SCHALTPULT"};
        case Consent: return {"WERK NULL   SCHLEUSE VIER",
            "Darf ich das Tor oeffnen, Bluete? Eine Feder wartet ueber der leeren Zeile. Darunter steht schon deine Unterschrift.",
            "NEIN SCHREIBEN","DIE ZEILE LEER LASSEN"};
        case Refusal: return {"BLUMENHELD",
            "Ich schreibe NEIN. Die Feder setzt ein Komma. NEIN, WIR KOENNEN NICHT LAENGER WARTEN. SCHLEUSE OEFFNEN. Unter uns knirscht die Kette.",
            "ZUR NOTBREMSE"};
        case Blank: return {"MILLA",
            "Du legst die Feder weg. Auf dem Blatt erscheint MIT MEINER ERLAUBNIS. Sogar dein krummes M hat es gelernt. Die Kette laeuft schon!",
            "ZUR NOTBREMSE"};
        case Wheel: return {"REAKTOR   SCHWUNGRAD",
            "Das Rad zieht das Tor hoch. Im Funk hoerst du Wasser rauschen. Wer kann die Speichen mit blossen Haenden festhalten?",
            "MARSCHALL","BRUMMFELS"};
        case Slip: return {"MARSCHALL",
            "Meine Haende biegen sich wie Draht! Wer von uns hat dieses Rad schon einmal jahrelang gehalten?",
            "NOCH EIN VERSUCH"};
        case Circuit: return {"REAKTOR   STROMKREIS",
            "Brummfels packt das Rad. Die Kette haelt. Das Tor steht einen Spalt offen. Wer kann die Kontakte fuer den Ruecklauf ueberbruecken?",
            "MARSCHALL","BLUMENHELD"};
        case Short: return {"BLUMENHELD",
            "Meine Wurzeln leiten den Strom direkt in den Boden. Wir brauchen die Kupferdraehte unter der Ruestung.",
            "NOCH EIN VERSUCH"};
        case Signal: return {"REAKTOR   STEUERBAND",
            "Der Marschall drueckt die Haende auf die Kontakte. Milla findet das Band, mit dem das Werk das Tor geoeffnet hat. Wie soll sie es abspielen?",
            "BAND VORWAERTS","BAND RUECKWAERTS"};
        case Loop: return {"MILLA",
            "Das Tor geht weiter auf! Bluete, denk an die Stelle, an der ich mir meinen Namen gegeben habe.",
            "NOCH EIN VERSUCH"};
        case Latch: return {"BRUMMFELS",
            "Der Dampf blendet ihn! Das Tor sinkt. Bluete, lass deine Wurzeln ins Schloss wachsen, bevor er wieder zielt.",
            "WURZELN INS SCHLOSS"};
        case Gate: return {"IDA   SCHLEUSENWACHE",
            "Der Kern ist dunkel. Das Tor bleibt zu. Mein Vater steht am Fenster. Moment. Die Feder auf seinem Tisch schreibt wieder. Seid ihr das?",
            "WIR SCHREIBEN NICHT"};
        case Choice: return {"BLUMENHELD",
            "Meine Wurzeln erreichen die Dorfleitung. Ich kann alle warnen. Dann bleibt das Werk am Draht. Kappe ich ihn, muessen wir von Haus zu Haus.",
            "WARNUNG SENDEN","LEITUNG KAPPEN"};
        case Beacon: return {"ENDE   DAS ECHO",
            "Die Familien sind oben am Hang. Milla klopft zweimal kurz, einmal lang. Aus allen zwoelf Haeusern kommt der vierte Schlag. Die Haeuser sind leer.",
            "ZUM DORF","NUR STORY NEU"};
        case Silence: return {"ENDE   DER ERSTE MORGEN",
            "Der Draht ist durch. Bei Sonnenaufgang klopft ihr an die letzte Tuer. Ein Kind fragt nach deinem Namen. Zum ersten Mal wartet die Welt, bis du antwortest.",
            "ZUM DORF","NUR STORY NEU"};
        default: return {};
        }
    }

    void choose(int option) {
        if (exploring()) {
            if (station<generator) {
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
        case LetGo: step=Wake; station=0; break;
        case Needle: step=Council; break;
        case Council: step=option ? AlarmFirst : HoistFirst; break;
        case HoistFirst: step=AlarmLast; break;
        case AlarmFirst: step=HoistLast; break;
        case HoistLast: case AlarmLast: step=Handover; break;
        case Handover: if (!option) step=Oath; break;
        case Oath: step=Order; break;
        case Order: step=option ? Clash : Ray; break;
        case Echo: step=option ? Repeat : Truce; break;
        case Repeat: step=Echo; break;
        case Stomp: step=option ? Rattle : Brother; break;
        case Memory:
            step=Workshop;
            station=0;
            while (station<generator && visited()) ++station;
            break;
        case Record: step=Hands; break;
        case Revision: step=Recognition; break;
        case Recognition: step=Verdict; break;
        case Verdict: step=Brake; break;
        case Consent: step=option ? Blank : Refusal; break;
        case Refusal: case Blank: step=Wheel; break;
        case Wheel: step=option ? Circuit : Slip; break;
        case Slip: step=Wheel; break;
        case Circuit: step=option ? Short : Signal; break;
        case Short: step=Circuit; break;
        case Signal: step=option ? Veil : Loop; break;
        case Loop: step=Signal; break;
        case Veil: step=option ? Trace : Latch; break;
        case Trace: step=Veil; break;
        case Latch: step=LastBeat; break;
        case LastBeat: step=Gate; break;
        case Gate: step=Choice; break;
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
        if (((next>=Door && next<=Gate) || (next>=Recognition && next<=LastBeat)) && (bits!=complete || place!=generator)) return false;
        if (next>=Council && next<=Oath && (bits || place)) return false;
        if (next>=Timber && (bits || place>=int(grips.size()))) return false;
        *this={Step(next),bits,place};
        return true;
    }
};
