// Accessibility test for the android-emulator-test job: sends QZ the actions a screen reader such
// as TalkBack sends, without TalkBack, so it runs on every emulator image. It connects as the
// shell's UiAutomation, as uiautomator does, which turns accessibility on in the app, waits until
// the screen stops changing, then:
// - moves the accessibility focus to a node below the screen, if there is one, and checks that QZ
//   scrolled it into view (CustomQtActivity -> nativeScrollToAccessibleObject),
// - moves the accessibility focus over the app's nodes; each one must take it,
// - can require focus:<name> to move accessibility focus and scroll a distant setting into view
//   without activating any external link;
// - presses the given buttons in turn (QZ presses a Qt button itself, nativeAccessibleClick, and
//   answers true; Qt 5.15 alone answers false for a button) and checks what each press shows.
//   An item that is not a Qt button with Accessible.onPressAction must answer true too (Qt 5.15.0
//   answers false although it ran the press, and TalkBack then taps the item a second time).
// Every line it prints starts with OK, FAIL or INFO; the last one is DONE.
//
//   CLASSPATH=/data/local/tmp/a11y-test.jar app_process / AccessibilityTest [--scroll] <press> [<press> ...]
//
// With --scroll a node below the screen must show within 30 s (the tiles of a device always reach
// below it, some seconds after it connected), so the scroll to the focus is checked, not passed over.
//
// A press is the start of a button's description, optionally with "=" and the start of the
// description of a node that the press must show within 5 s and that must still be there 2 s later
// (a second press, e.g. by auto repeat, would replace it). "_" stands for a space. A press that
// starts with "tap:" taps the middle of the node instead, as TalkBack does with a node it cannot
// press (in Qt 5.15 a ComboBox, or an ItemDelegate without Accessible.onPressAction); the node need
// not be clickable, but must be on the screen. "see:" and a description presses nothing: a node
// with that description must show within 5 s. "none:" and a text presses nothing either: no node
// on the screen may read exactly that text (its description or text). A press that starts with
// "told:" first moves the accessibility focus to the button unless it has it, as TalkBack does
// before a double tap, and the node it must show is the button itself under its new name: a screen
// reader must be told that name, by an event of QZ about a changed description with it, sent while
// the press is checked (CustomQtActivity -> focusedNameChanged), not only see it when it reads the
// node again.
// Example: Start=First-time_setup Increase_Resistance=Resistance:_1 tap:Settings=Tiles_Options
//          see:Speed,_Order_index:_0 none:0 told:General_Options,_Collapsed=General_Options,_Expanded
import android.accessibilityservice.AccessibilityServiceInfo;
import android.app.UiAutomation;
import android.graphics.Rect;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityNodeInfo;
import java.lang.reflect.Constructor;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

public class AccessibilityTest {
    private static final String PACKAGE = "org.cagnulen.qdomyoszwift";
    // QZ can take several seconds to publish its first virtual accessibility
    // focus after startup on a busy Android emulator.
    private static final int FOCUS_RETRIES = 60;
    private static UiAutomation automation;
    private static boolean scrollRequired;
    // The names QZ told in a change of a node's description since a "told:" press began (the
    // listener runs on the thread of the UiAutomation)
    private static final List<String> toldNames = new ArrayList<>();

    public static void main(String[] args) throws Exception {
        // AccessibilityInteractionClient makes a Handler on the main looper, which app_process lacks
        Looper.prepareMainLooper();
        HandlerThread thread = new HandlerThread("AccessibilityTest");
        thread.start();
        Class<?> connectionInterface = Class.forName("android.app.IUiAutomationConnection");
        Object connection = Class.forName("android.app.UiAutomationConnection").getConstructor().newInstance();
        Constructor<UiAutomation> constructor = UiAutomation.class.getConstructor(Looper.class, connectionInterface);
        automation = constructor.newInstance(thread.getLooper(), connection);
        // A real TalkBack probe must keep the accessibility service running
        // while UiAutomation reads its focus. Default connect() suppresses it.
        boolean keepServices = args.length > 0 && "--keep-services".equals(args[0]);
        if (keepServices) {
            args = Arrays.copyOfRange(args, 1, args.length);
            UiAutomation.class.getMethod("connect", int.class).invoke(automation,
                    UiAutomation.FLAG_DONT_SUPPRESS_ACCESSIBILITY_SERVICES);
        } else {
            UiAutomation.class.getMethod("connect").invoke(automation);
        }
        try {
            // Without interactive windows getRootInActiveWindow() may stay null on Android 9 for the
            // whole wait: AccessibilityStressTest.java tells why
            AccessibilityServiceInfo info = automation.getServiceInfo();
            info.flags |= AccessibilityServiceInfo.FLAG_RETRIEVE_INTERACTIVE_WINDOWS;
            automation.setServiceInfo(info);
            run(args);
        } finally {
            UiAutomation.class.getMethod("disconnect").invoke(automation);
            thread.quitSafely();
        }
        System.out.println("DONE");
    }

    private static void run(String[] presses) throws Exception {
        if (presses.length > 0 && presses[0].equals("--scroll")) {
            scrollRequired = true;
            presses = Arrays.copyOfRange(presses, 1, presses.length);
        }
        if (presses.length == 0) {
            System.out.println("FAIL no button to press given");
            return;
        }
        if (presses[0].equals("--activate-focused")) {
            // TalkBack handles a user's double tap by issuing ACTION_CLICK on
            // the accessibility-focused node. Invoke that same provider action
            // with the real service left enabled; raw touchscreen taps are not
            // TalkBack gestures and can hit a different view after UI changes.
            AccessibilityNodeInfo focused = null;
            for (int retry = 0; retry < FOCUS_RETRIES && focused == null; retry++) {
                AccessibilityNodeInfo root = automation.getRootInActiveWindow();
                AccessibilityNodeInfo candidate = root == null ? null
                        : root.findFocus(AccessibilityNodeInfo.FOCUS_ACCESSIBILITY);
                if (!isQzAccessibilityFocus(candidate)) {
                    for (AccessibilityNodeInfo node : appNodes()) {
                        if (isQzAccessibilityFocus(node)) {
                            candidate = node;
                            break;
                        }
                    }
                }
                if (isQzAccessibilityFocus(candidate)) {
                    focused = candidate;
                }
                if (focused == null) Thread.sleep(250);
            }
            if (focused == null) {
                System.out.println("FAIL no QZ accessibility focus to activate");
                return;
            }
            boolean activated = focused.performAction(AccessibilityNodeInfo.ACTION_CLICK);
            System.out.println(activated
                    ? "OK ACTION_CLICK sent to TalkBack-focused node " + describe(focused)
                    : "FAIL ACTION_CLICK rejected by TalkBack-focused node " + describe(focused));
            return;
        }
        // Read-only inspection for tests using a *real* TalkBack service.
        // Unlike the regular UiAutomation regression tests, do not set focus,
        // scroll, or invoke any control action here.
        if (presses[0].equals("--peek-focused")) {
            for (int retry = 0; retry < FOCUS_RETRIES; retry++) {
                AccessibilityNodeInfo root = automation.getRootInActiveWindow();
                AccessibilityNodeInfo focused = root == null ? null
                        : root.findFocus(AccessibilityNodeInfo.FOCUS_ACCESSIBILITY);
                if (isQzAccessibilityFocus(focused)) {
                    System.out.println("TALKBACK_FOCUS " + describe(focused));
                    return;
                }
                // Older Android providers can expose the focused bit in the
                // returned tree even when findFocus() is unavailable.
                for (AccessibilityNodeInfo node : appNodes()) {
                    if (isQzAccessibilityFocus(node)) {
                        System.out.println("TALKBACK_FOCUS " + describe(node));
                        return;
                    }
                }
                Thread.sleep(250);
            }
            System.out.println("FAIL no accessibility-focused node");
            return;
        }
        // Keep the real TalkBack service enabled, but set focus through the same
        // accessibility action it sends to a node after swipe navigation. This
        // is deterministic in CI, where adb shell input swipe is not recognized
        // as a TalkBack gesture by every emulator image.
        if (presses[0].equals("--focus-node")) {
            if (presses.length != 2) {
                System.out.println("FAIL --focus-node requires one name");
                return;
            }
            String name = presses[1].replace('_', ' ');
            // A real accessibility service can make Qt publish its first tree
            // later than the shell's first root-window read on a cold emulator.
            AccessibilityNodeInfo target = null;
            for (int retry = 0; retry < FOCUS_RETRIES; retry++) {
                target = find(name, false);
                if (target != null && target.isFocusable()) break;
                Thread.sleep(250);
            }
            if (target == null || !target.isFocusable()) {
                System.out.println("FAIL missing focusable node: " + name);
                for (AccessibilityNodeInfo node : appNodes()) {
                    System.out.println("INFO available node " + describe(node));
                }
                return;
            }
            if (!isQzAccessibilityFocus(target)
                    && !target.performAction(AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS)) {
                System.out.println("FAIL accessibility focus action was rejected: " + describe(target));
                return;
            }
            for (int retry = 0; retry < FOCUS_RETRIES; retry++) {
                AccessibilityNodeInfo root = automation.getRootInActiveWindow();
                AccessibilityNodeInfo focused = root == null ? null
                        : root.findFocus(AccessibilityNodeInfo.FOCUS_ACCESSIBILITY);
                if (!isQzAccessibilityFocus(focused)) {
                    for (AccessibilityNodeInfo node : appNodes()) {
                        if (isQzAccessibilityFocus(node)) {
                            focused = node;
                            break;
                        }
                    }
                }
                CharSequence description = focused == null ? null : focused.getContentDescription();
                if (isQzAccessibilityFocus(focused) && description != null
                        && startsWith(description.toString(), name)) {
                    System.out.println("OK accessibility focus on " + describe(focused));
                    return;
                }
                Thread.sleep(250);
            }
            System.out.println("FAIL accessibility focus did not settle on " + name);
            return;
        }
        if (presses[0].equals("--focus-and-activate")) {
            if (presses.length != 2) {
                System.out.println("FAIL --focus-and-activate requires one name");
                return;
            }
            String name = presses[1].replace('_', ' ');
            AccessibilityNodeInfo target = null;
            for (int retry = 0; retry < FOCUS_RETRIES; retry++) {
                target = find(name, false);
                if (target != null && target.isFocusable()) break;
                Thread.sleep(250);
            }
            if (target == null || !target.isFocusable()) {
                System.out.println("FAIL missing focusable node: " + name);
                for (AccessibilityNodeInfo node : appNodes()) {
                    System.out.println("INFO available node " + describe(node));
                }
                return;
            }
            if (!isQzAccessibilityFocus(target)
                    && !target.performAction(AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS)) {
                System.out.println("FAIL accessibility focus action was rejected: " + describe(target));
                return;
            }
            AccessibilityNodeInfo focused = null;
            for (int retry = 0; retry < FOCUS_RETRIES; retry++) {
                AccessibilityNodeInfo root = automation.getRootInActiveWindow();
                AccessibilityNodeInfo candidate = root == null ? null
                        : root.findFocus(AccessibilityNodeInfo.FOCUS_ACCESSIBILITY);
                if (!isQzAccessibilityFocus(candidate)) {
                    for (AccessibilityNodeInfo node : appNodes()) {
                        if (isQzAccessibilityFocus(node)) {
                            candidate = node;
                            break;
                        }
                    }
                }
                if (isQzAccessibilityFocus(candidate)) {
                    CharSequence description = candidate.getContentDescription();
                    if (description != null && startsWith(description.toString(), name)) {
                        focused = candidate;
                        break;
                    }
                }
                Thread.sleep(250);
            }
            if (focused == null) {
                System.out.println("FAIL TalkBack did not retain accessibility focus on " + name);
                return;
            }
            boolean activated = focused.performAction(AccessibilityNodeInfo.ACTION_CLICK);
            System.out.println(activated
                    ? "OK TalkBack focus and ACTION_CLICK on " + describe(focused)
                    : "FAIL TalkBack-focused node rejected ACTION_CLICK: " + describe(focused));
            return;
        }
        if (presses[0].equals("--peek-node")) {
            if (presses.length != 2) {
                System.out.println("FAIL --peek-node requires one name");
                return;
            }
            String name = presses[1].replace('_', ' ');
            // On a cold Android 17 emulator, QZ can be foreground while Qt is
            // still creating its virtual accessibility tree. Wait just as the
            // focus-and-activate probe does instead of treating that startup
            // window as a missing label.
            AccessibilityNodeInfo node = null;
            for (int retry = 0; retry < FOCUS_RETRIES; retry++) {
                node = find(name, false);
                if (node != null && node.isFocusable()) {
                    break;
                }
                Thread.sleep(250);
            }
            if (node == null || !node.isFocusable()) {
                System.out.println("FAIL missing focusable node: " + name);
            } else {
                System.out.println("TALKBACK_NODE " + describe(node));
            }
            return;
        }
        // Inject a TalkBack-style double tap on the label side of a full-row
        // setting while the real accessibility service remains enabled.
        if (presses[0].equals("--double-tap-node-left")) {
            if (presses.length != 2) {
                System.out.println("FAIL --double-tap-node-left requires one name");
                return;
            }
            String name = presses[1].replace('_', ' ');
            AccessibilityNodeInfo node = find(name, false);
            if (node == null) {
                System.out.println("FAIL missing node to tap: " + name);
                return;
            }
            Rect bounds = new Rect();
            node.getBoundsInScreen(bounds);
            float x = bounds.left + bounds.width() / 5f;
            float y = bounds.centerY();
            if (!tapAt(node, x, y))
                return;
            Thread.sleep(80);
            if (!tapAt(node, x, y))
                return;
            Thread.sleep(1000);
            AccessibilityNodeInfo after = find(name, false);
            System.out.println(after == null ? "FAIL node disappeared after double tap"
                    : "OK label double tap " + describe(after));
            return;
        }
        List<AccessibilityNodeInfo> nodes = waitForAppNodes();
        if (nodes.isEmpty()) {
            AccessibilityNodeInfo root = automation.getRootInActiveWindow();
            CharSequence active = root == null ? null : root.getPackageName();
            String nativeText = firstText(root);
            if (active == null || !active.toString().equals(PACKAGE)) {
                System.out.println("FAIL the active window is " + active + ", not QZ");
            } else if (nativeText != null) {
                // e.g. the native "Permissions Required" dialog, if the job did not answer it in the settings
                System.out.println("FAIL a native window of QZ is in front: '" + nativeText + "'");
            } else {
                System.out.println("FAIL no accessibility node of QZ with a description: Qt accessibility is off");
            }
            return;
        }
        // Qt builds the page in steps after a start or a window in front of it: a node read too
        // early may be gone by the time an action is sent to it
        nodes = waitForSettledNodes();
        if (nodes == null) {
            System.out.println("FAIL the screen of QZ did not stop changing in 30 s");
            return;
        }
        System.out.println("OK " + nodes.size() + " nodes of QZ with a description");
        for (AccessibilityNodeInfo node : nodes) {
            System.out.println("INFO node " + describe(node));
        }

        if (!focusBelowScreen(nodes)) {
            return;
        }

        int focused = 0;
        for (AccessibilityNodeInfo node : appNodes()) {
            if (focused == 10) {
                break;
            }
            if (node.isFocusable()) {
                if (!node.performAction(AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS)) {
                    System.out.println("FAIL focus not taken by " + describe(node));
                    return;
                }
                focused++;
                Thread.sleep(300);
            }
        }
        if (focused == 0) {
            System.out.println("FAIL no focusable node of QZ");
            return;
        }
        System.out.println("OK focus moved over " + focused + " nodes");

        for (String press : presses) {
            if (!press(press)) {
                return;
            }
        }
    }

    // The focusable node that ends lowest below the screen gets the focus, and must then be on it
    private static boolean focusBelowScreen(List<AccessibilityNodeInfo> nodes) throws Exception {
        AccessibilityNodeInfo root = automation.getRootInActiveWindow();
        if (root == null) {
            System.out.println("FAIL no active window");
            return false;
        }
        Rect screen = new Rect();
        root.getBoundsInScreen(screen);
        AccessibilityNodeInfo lowest = lowestBelow(nodes, screen);
        // the tiles of a device show some seconds after it connected, later than the page settles:
        // wait for them up to 30 s, as a press waits for its button, then for the page
        for (int i = 0; scrollRequired && lowest == null && i < 60; i++) {
            Thread.sleep(500);
            if (lowestBelow(appNodes(), screen) != null) {
                nodes = waitForSettledNodes();
                if (nodes == null) {
                    System.out.println("FAIL the screen of QZ did not stop changing in 30 s after the tiles showed");
                    return false;
                }
                lowest = lowestBelow(nodes, screen);
                break;
            }
        }
        Rect bounds = new Rect();
        int bottom = screen.bottom;
        if (lowest != null) {
            lowest.getBoundsInScreen(bounds);
            bottom = bounds.bottom;
        }
        if (lowest == null) {
            if (scrollRequired) {
                System.out.println("FAIL no focusable node below the screen in 30 s: the scroll to the focus is not checked");
                return false;
            }
            System.out.println("INFO every node is on the screen: no scroll to the focus to check");
            return true;
        }
        String description = lowest.getContentDescription().toString();
        if (!lowest.performAction(AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS)) {
            System.out.println("FAIL focus not taken by " + describe(lowest));
            return false;
        }
        // the scroll runs on the Qt thread, which can be busy for seconds after a start while a
        // device connects (7 s seen on the API 36 emulator, 17 s in a Bluetooth call of the
        // virtual device on API 35, while the page looked settled): wait for it up to 30 s
        AccessibilityNodeInfo moved = null;
        boolean inView = false;
        for (int i = 0; i < 60 && !inView; i++) {
            Thread.sleep(500);
            // the same node, or, when the view made its item anew while scrolling (a GridView
            // does), the node with the same whole description; a read between the old item and
            // the new one finds neither, so a miss is only a miss once the 30 s are over
            moved = null;
            for (AccessibilityNodeInfo node : appNodes()) {
                if (node.equals(lowest)) {
                    moved = node;
                    break;
                }
                if (moved == null && description.equals(String.valueOf(node.getContentDescription()))) {
                    moved = node;
                }
            }
            if (moved != null) {
                moved.getBoundsInScreen(bounds);
                inView = bounds.top >= screen.top && bounds.bottom <= screen.bottom;
            }
        }
        if (moved == null) {
            AccessibilityNodeInfo active = automation.getRootInActiveWindow();
            System.out.println("FAIL '" + description + "' is gone after the focus, the active window is "
                    + (active == null ? null : active.getPackageName()));
            for (AccessibilityNodeInfo node : appNodes()) {
                System.out.println("INFO node " + describe(node));
            }
            return false;
        }
        if (!inView) {
            System.out.println("FAIL not scrolled into view: " + describe(moved) + " " + bounds.toShortString()
                    + ", screen " + screen.toShortString());
            return false;
        }
        System.out.println("OK scrolled into view on focus: '" + description + "' from bottom " + bottom
                + " to " + bounds.toShortString());
        return true;
    }

    // The focusable node that ends lowest below the screen, or null
    private static AccessibilityNodeInfo lowestBelow(List<AccessibilityNodeInfo> nodes, Rect screen) {
        AccessibilityNodeInfo lowest = null;
        Rect bounds = new Rect();
        int bottom = screen.bottom;
        for (AccessibilityNodeInfo node : nodes) {
            node.getBoundsInScreen(bounds);
            if (node.isFocusable() && bounds.bottom > bottom) {
                lowest = node;
                bottom = bounds.bottom;
            }
        }
        return lowest;
    }

    private static boolean press(String press) throws Exception {
        if (press.startsWith("focus:")) {
            return focus(press.substring("focus:".length()).replace('_', ' '));
        }
        if (press.startsWith("see:")) {
            return see(press.substring("see:".length()).replace('_', ' '));
        }
        if (press.startsWith("none:")) {
            return none(press.substring("none:".length()).replace('_', ' '));
        }
        boolean told = press.startsWith("told:");
        if (told) {
            press = press.substring("told:".length());
        }
        boolean tap = press.startsWith("tap:");
        if (tap) {
            press = press.substring("tap:".length());
        }
        press = press.replace('_', ' ');
        int sign = press.indexOf('=');
        String button = sign < 0 ? press : press.substring(0, sign);
        String expect = sign < 0 ? null : press.substring(sign + 1);
        AccessibilityNodeInfo target = find(button, !tap);
        // the tiles show once the device is connected, later when a window of another app (Health
        // Connect on API 35+) was over QZ: wait for the button up to 30 s, then for its page
        boolean waited = target == null;
        for (int i = 0; i < 60 && target == null; i++) {
            Thread.sleep(500);
            target = find(button, !tap);
        }
        if (waited && target != null) {
            waitForSettledNodes();
            target = find(button, !tap);
        }
        if (target == null) {
            System.out.println("FAIL no button '" + button + "' on screen");
            return false;
        }
        if (expect != null && findShown(expect) != null) {
            System.out.println("FAIL '" + expect + "' is on screen before '" + button + "' is pressed");
            return false;
        }
        if (told && (expect == null || !focusToTell(target))) {
            if (expect == null) {
                System.out.println("FAIL told: needs the new name after '=': " + button);
            }
            return false;
        }
        if (tap) {
            if (!tap(target)) {
                return false;
            }
        }
        boolean handled = tap || target.performAction(AccessibilityNodeInfo.ACTION_CLICK);
        // QZ answers false when its Qt thread is busy for 3 s, as it can be just after a device
        // connected, and then presses nothing: again for 10 s. TalkBack taps the middle of a node
        // it got false for, so a press that ran although false was answered would run twice
        for (int i = 0; i < 10 && !handled; i++) {
            System.out.println("INFO press refused: " + describe(target) + " enabled=" + target.isEnabled()
                    + " visible=" + target.isVisibleToUser());
            Thread.sleep(1000);
            if (expect != null && findShown(expect) != null) {
                System.out.println("FAIL pressed '" + button + "', but QZ answered false: TalkBack would press it again");
                return false;
            } else {
                AccessibilityNodeInfo again = find(button, true);
                if (again != null) {
                    target = again;
                    handled = target.performAction(AccessibilityNodeInfo.ACTION_CLICK);
                }
            }
        }
        if (!handled) {
            System.out.println("FAIL press not handled by QZ: " + describe(target));
            return false;
        }
        if (expect == null) {
            Thread.sleep(1000);
            System.out.println("OK pressed " + describe(target));
            return true;
        }
        Thread.sleep(500);
        AccessibilityNodeInfo shown = waitShown(expect);
        if (shown == null) {
            System.out.println("FAIL pressed '" + button + "', but no '" + expect + "' in 5 s");
            for (AccessibilityNodeInfo node : appNodes(true)) {
                System.out.println("INFO node " + describe(node));
            }
            return false;
        }
        Thread.sleep(2000);
        if (findShown(expect) == null) {
            System.out.println("FAIL pressed '" + button + "': '" + expect + "' showed and went away (pressed twice?)");
            return false;
        }
        System.out.println("OK pressed '" + button + "': " + describe(shown));
        return !told || told(button, expect);
    }

    // Before a "told:" press: the accessibility focus on the button unless it has it (a second press
    // of the same button, as TalkBack leaves the focus there; Qt answers false to a focus on the node
    // that has it), and its node read once more from QZ, as TalkBack reads the node it put the focus
    // on (QZ keeps the name read then: the name before the press); from here on each change of a
    // description QZ sends is kept
    private static boolean focusToTell(AccessibilityNodeInfo target) {
        target.refresh();
        if (!target.isAccessibilityFocused()
                && !target.performAction(AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS)) {
            System.out.println("FAIL focus not taken by " + describe(target));
            return false;
        }
        target.refresh();
        synchronized (toldNames) {
            toldNames.clear();
        }
        automation.setOnAccessibilityEventListener(new UiAutomation.OnAccessibilityEventListener() {
            @Override
            public void onAccessibilityEvent(AccessibilityEvent event) {
                CharSequence source = event.getPackageName();
                CharSequence name = event.getContentDescription();
                if (event.getEventType() == AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED
                        && (event.getContentChangeTypes() & AccessibilityEvent.CONTENT_CHANGE_TYPE_CONTENT_DESCRIPTION) != 0
                        && source != null && source.toString().equals(PACKAGE) && name != null) {
                    synchronized (toldNames) {
                        toldNames.add(name.toString());
                    }
                }
            }
        });
        return true;
    }

    // Simulate a TalkBack swipe to an item, including Qt's scroll-to-accessibility-focus.
    // Focus alone must never activate the item or switch the foreground app to a browser.
    private static boolean focus(String text) throws Exception {
        AccessibilityNodeInfo target = find(text, false);
        if (target == null || !target.isFocusable()) {
            System.out.println("FAIL '" + text + "' is absent or not accessibility-focusable");
            return false;
        }
        if (!target.performAction(AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS)) {
            System.out.println("FAIL cannot accessibility-focus '" + text + "'");
            return false;
        }
        for (int i = 0; i < 60; i++) {
            AccessibilityNodeInfo root = automation.getRootInActiveWindow();
            if (root == null || root.getPackageName() == null
                    || !PACKAGE.equals(root.getPackageName().toString())) {
                System.out.println("FAIL focusing '" + text + "' left QZ (active window "
                        + (root == null ? null : root.getPackageName()) + ")");
                return false;
            }
            Rect screen = new Rect();
            root.getBoundsInScreen(screen);
            for (AccessibilityNodeInfo node : appNodes()) {
                CharSequence desc = node.getContentDescription();
                if (desc == null || !startsWith(desc.toString(), text) || !node.isAccessibilityFocused()) {
                    continue;
                }
                Rect bounds = new Rect();
                node.getBoundsInScreen(bounds);
                if (!bounds.isEmpty() && screen.contains(bounds.centerX(), bounds.centerY())) {
                    System.out.println("OK accessible focus reached '" + text + "' " + bounds.toShortString());
                    return true;
                }
            }
            Thread.sleep(500);
        }
        System.out.println("FAIL '" + text + "' did not scroll into view with accessibility focus in 30 s");
        return false;
    }

    // After a "told:" press: the new name must have come in a change of a description. The clicked
    // event carries it too, but from that event TalkBack says only the state of a checkable node
    private static boolean told(String button, String expect) {
        automation.setOnAccessibilityEventListener(null);
        List<String> names;
        synchronized (toldNames) {
            names = new ArrayList<>(toldNames);
        }
        for (String name : names) {
            if (startsWith(name, expect)) {
                System.out.println("OK told the new name of '" + button + "': '" + name + "'");
                return true;
            }
        }
        System.out.println("FAIL pressed '" + button + "': '" + expect + "' shows, but a screen reader was not told"
                + " (no change of a description with it; told: " + names + ")");
        return false;
    }

    // A node with this description must show within 5 s, nothing is pressed
    private static boolean see(String text) throws Exception {
        AccessibilityNodeInfo shown = waitShown(text);
        if (shown == null) {
            System.out.println("FAIL no '" + text + "' in 5 s");
            for (AccessibilityNodeInfo node : appNodes(true)) {
                System.out.println("INFO node " + describe(node));
            }
            return false;
        }
        System.out.println("OK seen " + describe(shown));
        return true;
    }

    // No node on the screen may read exactly this text, e.g. the bare value of a field, a stop of
    // its own read without the label of the field
    private static boolean none(String text) {
        Rect bounds = new Rect();
        for (AccessibilityNodeInfo node : appNodes()) {
            node.getBoundsInScreen(bounds);
            CharSequence description = node.getContentDescription();
            CharSequence shownText = node.getText();
            if (!bounds.isEmpty() && ((description != null && text.equals(description.toString()))
                    || (shownText != null && text.equals(shownText.toString())))) {
                System.out.println("FAIL '" + text + "' is a node of its own: " + describe(node)
                        + " " + bounds.toShortString());
                return false;
            }
        }
        System.out.println("OK no node '" + text + "'");
        return true;
    }

    // A tap of a finger in the middle of the node, which must be on the screen
    private static boolean tap(AccessibilityNodeInfo node) throws Exception {
        AccessibilityNodeInfo root = automation.getRootInActiveWindow();
        Rect screen = new Rect();
        if (root != null) {
            root.getBoundsInScreen(screen);
        }
        Rect bounds = new Rect();
        node.getBoundsInScreen(bounds);
        if (bounds.isEmpty() || !screen.contains(bounds.centerX(), bounds.centerY())) {
            System.out.println("FAIL cannot tap " + describe(node) + ": its middle is off the screen "
                    + bounds.toShortString() + ", screen " + screen.toShortString());
            return false;
        }
        return tapAt(node, bounds.exactCenterX(), bounds.exactCenterY());
    }

    private static boolean tapAt(AccessibilityNodeInfo node, float x, float y) throws Exception {
        AccessibilityNodeInfo root = automation.getRootInActiveWindow();
        Rect screen = new Rect();
        if (root != null) {
            root.getBoundsInScreen(screen);
        }
        if (screen.isEmpty() || !screen.contains((int) x, (int) y)) {
            System.out.println("FAIL cannot tap " + describe(node) + " at " + x + "," + y
                    + ": screen " + screen.toShortString());
            return false;
        }
        long down = SystemClock.uptimeMillis();
        boolean injected = true;
        int[] actions = {MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP};
        for (int action : actions) {
            if (action == MotionEvent.ACTION_UP) {
                Thread.sleep(100);
            }
            MotionEvent event = MotionEvent.obtain(down, SystemClock.uptimeMillis(), action,
                    x, y, 0);
            event.setSource(InputDevice.SOURCE_TOUCHSCREEN);
            injected &= automation.injectInputEvent(event, true);
            event.recycle();
        }
        if (!injected) {
            System.out.println("FAIL tap not injected on " + describe(node));
            return false;
        }
        System.out.println("INFO tapped " + describe(node) + " at " + x + "," + y);
        return true;
    }

    // The first node whose description starts with the text, and not with a longer number
    // ("Resistance: 1" is not "Resistance: 12"); a button must be clickable. A node with no
    // size is not shown: Qt keeps the items of a hidden page (one under the top page of a
    // StackView) and of a closed section in the tree, with empty bounds. A button with no size
    // is taken only when no button of that name has one: Qt 5.15 gives no bounds to some items
    // on the screen too (the Bluetooth icon of the home page, a MouseArea it takes as hidden)
    private static AccessibilityNodeInfo find(String text, boolean clickable) {
        return find(text, clickable, false);
    }

    // A value ("Resistance: 2") as QZ has it now. Android keeps the nodes it read in a cache and
    // drops one only on an event about it, and Qt 5.15.0 sends none when a name changes: a read
    // made just before a tile shows its new value would be kept for good. Each node is read
    // again from QZ (refresh), so a check sees the value, not the cache
    private static AccessibilityNodeInfo findShown(String text) {
        return find(text, false, true);
    }

    // findShown() until the value shows, for 5 s by the clock: a read of each node from QZ takes
    // a while on a page with many of them
    private static AccessibilityNodeInfo waitShown(String text) throws Exception {
        long until = SystemClock.uptimeMillis() + 5000;
        AccessibilityNodeInfo shown = findShown(text);
        while (shown == null && SystemClock.uptimeMillis() < until) {
            Thread.sleep(500);
            shown = findShown(text);
        }
        return shown;
    }

    private static AccessibilityNodeInfo find(String text, boolean clickable, boolean fresh) {
        Rect bounds = new Rect();
        AccessibilityNodeInfo noSize = null;
        for (AccessibilityNodeInfo node : appNodes(fresh)) {
            CharSequence description = node.getContentDescription();
            if ((!clickable || node.isClickable()) && description != null
                    && startsWith(description.toString(), text)) {
                node.getBoundsInScreen(bounds);
                if (!bounds.isEmpty()) {
                    return node;
                }
                if (clickable && noSize == null) {
                    noSize = node;
                }
            }
        }
        return noSize;
    }

    private static boolean startsWith(String description, String text) {
        if (!description.startsWith(text)) {
            return false;
        }
        return description.length() == text.length() || text.isEmpty()
                || !Character.isDigit(text.charAt(text.length() - 1))
                || !Character.isDigit(description.charAt(text.length()));
    }

    // Qt adds its accessibility nodes once accessibility is on: wait for them up to 20 s
    private static List<AccessibilityNodeInfo> waitForAppNodes() throws Exception {
        for (int i = 0; i < 40; i++) {
            List<AccessibilityNodeInfo> nodes = appNodes();
            if (!nodes.isEmpty()) {
                return nodes;
            }
            Thread.sleep(500);
        }
        return new ArrayList<>();
    }

    // The nodes once their buttons are the same in two reads a second apart: values change on
    // their own (a running "Elapsed", "Next search in 3 s"), buttons only while a page is built;
    // null after 30 s
    private static List<AccessibilityNodeInfo> waitForSettledNodes() throws Exception {
        String last = null;
        String now = null;
        for (int i = 0; i < 30; i++) {
            List<AccessibilityNodeInfo> nodes = appNodes();
            now = snapshot(nodes);
            if (now.equals(last)) {
                return nodes;
            }
            if (i < 29) {
                last = now;
                Thread.sleep(1000);
            }
        }
        // what kept changing: the lines of the last read that the one before did not have
        for (String line : now.split("\n")) {
            if (!last.contains(line + "\n")) {
                System.out.println("INFO still changing: " + line);
            }
        }
        return null;
    }

    private static String snapshot(List<AccessibilityNodeInfo> nodes) {
        StringBuilder out = new StringBuilder();
        Rect bounds = new Rect();
        for (AccessibilityNodeInfo node : nodes) {
            node.getBoundsInScreen(bounds);
            // a button with no size is not on the page, whatever its name says about a device
            if (node.isClickable() && !bounds.isEmpty()) {
                out.append(node.getContentDescription()).append(' ').append(bounds.toShortString()).append('\n');
            }
        }
        return out.toString();
    }

    private static List<AccessibilityNodeInfo> appNodes() {
        return appNodes(false);
    }

    private static List<AccessibilityNodeInfo> appNodes(boolean fresh) {
        List<AccessibilityNodeInfo> out = new ArrayList<>();
        AccessibilityNodeInfo root = automation.getRootInActiveWindow();
        if (root != null && root.getPackageName() != null && root.getPackageName().toString().equals(PACKAGE)) {
            collect(root, out, fresh);
        }
        return out;
    }

    // fresh: each node read again from QZ, past Android's cache (a node gone since is left out)
    private static void collect(AccessibilityNodeInfo node, List<AccessibilityNodeInfo> out, boolean fresh) {
        if (node == null || (fresh && !node.refresh())) {
            return;
        }
        CharSequence description = node.getContentDescription();
        if (description != null && description.length() > 0) {
            out.add(node);
        }
        for (int i = 0; i < node.getChildCount(); i++) {
            collect(node.getChild(i), out, fresh);
        }
    }

    // The first text of a native Android view in the tree; Qt sets descriptions, not texts
    private static String firstText(AccessibilityNodeInfo node) {
        if (node == null) {
            return null;
        }
        CharSequence text = node.getText();
        if (text != null && text.length() > 0) {
            return text.toString();
        }
        for (int i = 0; i < node.getChildCount(); i++) {
            String found = firstText(node.getChild(i));
            if (found != null) {
                return found;
            }
        }
        return null;
    }

    private static String describe(AccessibilityNodeInfo node) {
        return "'" + node.getContentDescription() + "' class=" + node.getClassName()
                + " clickable=" + node.isClickable() + " focusable=" + node.isFocusable()
                + " checkable=" + node.isCheckable() + " checked=" + node.isChecked()
                + " scrollable=" + node.isScrollable();
    }

    private static boolean isQzAccessibilityFocus(AccessibilityNodeInfo node) {
        CharSequence packageName = node == null ? null : node.getPackageName();
        CharSequence description = node == null ? null : node.getContentDescription();
        return node != null && packageName != null && PACKAGE.contentEquals(packageName)
                && node.isAccessibilityFocused() && node.isFocusable()
                && description != null && description.length() > 0;
    }
}
