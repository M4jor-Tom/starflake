Feature: Camera
  How the pilot ship is framed.

  Scenario: The camera is aligned at rest with the crosshair centred
    Given a pilot ship at rest with the crosshair centred
    Then the camera is at the "camera.offset" in the ship's own frame
    And the camera looks along the nose with the ship's up as its up
    And the field of view is the "camera.fov_degrees"
    And nothing farther than the "camera.far_plane" is drawn

  Scenario: The camera follows the ship smoothly
    When the ship moves or turns
    Then the camera closes the gap to its "camera.offset" position at the "camera.follow_rate"

  Scenario: The camera snaps into place when a session starts and after a jump
    When a solo session starts
    Then the camera is at once at its "camera.offset" position
    When the pilot ship jumps to another star system
    Then the camera is at once at its "camera.offset" position

  Scenario: The camera does not snap on respawn
    When the pilot ship is destroyed and comes back at the arrival point
    Then the camera closes the gap to its "camera.offset" position at the "camera.follow_rate"

  Scenario: The view turns ahead of the ship
    Given a running session
    When the player places the crosshair at full steering to the right
    And the crosshair stays there for 0.1 seconds
    Then the ship has turned right by 0.18 radians
    And the camera has turned right by 0.391 radians
    And the requested aim is right of the camera centre line
    When the player centres the crosshair
    Then the lead decreases without turning the ship
