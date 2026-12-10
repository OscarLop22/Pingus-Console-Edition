;; -*- scheme -*-
;;
;; PS Vita controls, the Wii U layout adapted to the Vita's buttons (no
;; ZL/ZR, no stick clicks, Cross/Circle in the Wii U's A/B roles).
;;
;; Buttons: cross circle square triangle l r start select up down left right,
;;          and "touch" (the front touch screen).
;;
;; To change the controls without rebuilding, copy this file to
;; ux0:data/pingus/controller.scm and edit it there.

(pingus-controller
 (controls
  ;; cursor: touch screen, left stick
  (standard-pointer
   (vita:pointer (speed 1000)))

  ;; camera: right stick, D-pad
  (standard-scroller
   (vita:scroller (speed 1000))
   (core:button-scroller
    (up    (vita:button (button "up")))
    (down  (vita:button (button "down")))
    (left  (vita:button (button "left")))
    (right (vita:button (button "right")))))

  ;; click
  (primary-button
   (vita:button (button "touch"))
   (vita:button (button "cross")))

  ;; right click
  (secondary-button
   (vita:button (button "circle")))

  ;; previous / next ability
  (action-up-button
   (vita:button (button "l")))

  (action-down-button
   (vita:button (button "r")))

  ;; pause
  (pause-button
   (vita:button (button "start")))

  ;; fast forward while held (Wii U: X, the top face button)
  (fast-forward-button
   (vita:button (button "triangle")))

  ;; blow up all pingus (Wii U: Y, the left face button)
  (armageddon-button
   (vita:button (button "square")))

  ;; give up the level / back in the menus
  (escape-button
   (vita:button (button "select")))
  ))

;; EOF ;;
