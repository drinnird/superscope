# Mechanical design — disposable chestpiece, captured dual O-rings

## Owner-selected architecture
Use a hospital-provided disposable stethoscope chestpiece with the original diaphragm and acoustic chamber intact. Remove the earpiece tubing and insert the exposed hollow metal male stem into the reusable Superscope housing. Two O-rings are installed into matching grooves while the two printed housing halves are separated; closing the halves captures the rings. They provide radial friction, support and acoustic sealing around the stem. No custom diaphragm, external tubing, complex valve, OMES mechanism or custom PCB. No CAD has been produced for this concept yet.

## Socket and microphone interface
Stem bore -> small enclosed air gap -> unobstructed MEMS acoustic opening. Seal the acoustic path around the stem, the split seam in that path, and the microphone port interface. The complete electronics enclosure and PCB do NOT require an airtight seal. Use a positive depth stop on the stem shoulder or socket (never on the mic); allow adequate tip clearance. Provide a smooth lead-in chamfer, groove support, separated ring seats, aligned screw-fastened halves, and clearance around rigid stem surfaces. Use a compliant port gasket if necessary; avoid blocking the port. Keep chamber dead volume small, but test frequency response before choosing dimensions. O-rings may reduce mechanical coupling but cannot guarantee handling-noise suppression. Friction retention is not a positive lock; test removal and accidental pull-out.

Initial prototype suggestions, not final dimensions: silicone 50–60 Shore A; 1–2 mm cross-section; nominal 10–15% radial squeeze as starting point, subject to actual ring tolerances, stretch, groove fill, stem finish/barbs and manufacturer guidance. Prefer dry assembly for acoustic/cleanliness reasons. Verify compatibility with cleaning agents and material degradation; do not assume printed surfaces are disinfectable.

## Measurement worksheet (unfilled until physical sample)
| Measurement | Value (mm) |
|---|---|
| Stem outer diameter at each ring location | TBD |
| Maximum barb diameter / profile | TBD |
| Stem bore inner diameter | TBD |
| Usable insertion length / shoulder location | TBD |
| Chestpiece maximum diameter / height | TBD |
| MEMS port coordinates and PCB thickness | TBD |
| Available enclosure volume and screw clearance | TBD |

## Bench acceptance before final CAD
Compare direct acoustic coupling and temporary sealed/unsealed prototypes using known low-frequency signals and an acoustic phantom. Record raw PCM; sweep nominal 20 Hz–8 kHz and quantify transfer response, noise floor, repeatability, clipping and seal sensitivity. Compare ambient speech/noise pickup and handling artifacts; no algorithm should compensate for uncharacterized coupling. Measure insertion/removal force, rocking, repeated cycles, O-ring wear and stem-to-mic clearance. Check seam and port leaks separately. Confirm disposable chestpiece intended use and cleaning/disinfection workflow; no cross-patient reuse of single-use components; prototype is not approved for patient assessment. Use measured geometry to build CAD, not guessed dimensions.

Contact estimation is software-only initially: raw/pre-gain energy, spectrum, motion artifacts and confidence. No automatic gain control, automatic mute, recording stop or claim of verified skin contact. Physical contact sensors remain deferred.


## Microphone power update

Keep VDD connected to 3.3 V, DATA GPIO25, CLK GPIO26, SEL GND. No additional power switch or GPIO supply at this stage. Clock-stop sleep is independent of the dual O-ring socket. Measure standby current and acoustic response before finalizing enclosure.
