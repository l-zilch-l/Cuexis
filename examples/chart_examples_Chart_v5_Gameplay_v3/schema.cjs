// Read generated instances from generate.py, never fetch schemas from the network.
const fs = require("node:fs");
const path = require("node:path");
const Ajv = require("ajv");
const Ajv2020 = require("ajv/dist/2020");
for (const [file, instance] of Object.entries(JSON.parse(fs.readFileSync(0, "utf8")))) {
  const schema = JSON.parse(fs.readFileSync(path.resolve(__dirname, "../../schemas", file), "utf8"));
  const Validator = schema.$schema.includes("2020-12") ? Ajv2020 : Ajv;
  const validate = new Validator({strict: false}).compile(schema);
  if (!validate(instance)) {
    console.error(file, validate.errors.slice(0, 6));
    process.exitCode = 1;
  } else {
    console.log("OK", file);
  }
}
