// Zyper, pixel art on the File Transfer page's own rig (DESIGN.md 10, 11.15):
// four stills over each other, one shown at a time. He breathes at rest and
// blinks (board.js); "hop" hops once (success), "tilt" cocks his head
// (something went wrong), "shut" shuts his eyes (a code being typed).
import { html } from "../http.js";

export function zyper(state = "", size = "", carry = "") {
  return html`<div class="${["zy", state, size].filter(Boolean).join(" ")}" aria-hidden="true">
<img class="rest" src="/board/zyper.svg" alt=""><img class="shut" src="/board/zyper-shut.svg" alt=""><img class="wrong" src="/board/zyper-wrong.svg" alt=""><img class="land" src="/board/zyper-land.svg" alt="">${carry ? html`<img class="carry" src="${`/board/${carry}.svg`}" alt="">` : ""}</div>`;
}

// His whole body from the side, as the launcher draws him: "stand", his tail
// wagging, or "fly", in his cape
export const zyperSide = pose => html`<i class="zyside ${pose}" aria-hidden="true"></i>`;
