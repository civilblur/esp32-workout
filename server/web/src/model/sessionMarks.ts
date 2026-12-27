/**
 * What a log-out leaves behind for the next start, in `localStorage`, which outlasts a failing database. A browser that
 * refuses to store it keeps it for the tab.
 */
function mark(key: string) {
  let unstored = false;
  return {
    isSet(): boolean {
      try {
        return unstored || localStorage.getItem(key) !== null;
      } catch {
        return unstored;
      }
    },
    set(): void {
      try {
        localStorage.setItem(key, '1');
        unstored = false;
      } catch {
        unstored = true;
      }
    },
    unset(): void {
      unstored = false;
      try {
        localStorage.removeItem(key);
      } catch {
        // Nothing was stored.
      }
    },
  };
}

/** The replica cache is not to be read: it goes at the next login, once it is erased. */
export const loggedOut = mark('sibyl-logged-out');

/** The server has not had a LOG OUT yet (GLOSSARY "Pending logout"). */
export const logoutPending = mark('sibyl-logout-pending');
