from flask import Flask
from flask import render_template
from flask import jsonify
from flask import Response

import db
import hike

app = Flask(__name__)
hdb = db.HubDatabase()

@app.route('/')
def get_home():
    sessions = hdb.get_sessions() 
    return render_template('home.html', sessions=sessions)

@app.route('/sessions')
def get_sessions():
    sessions = hdb.get_sessions() 
    sessions = list(map(lambda s: hike.to_list(s), sessions))
    print(sessions)
    return jsonify(sessions)

@app.route('/sessions/<id>')
def get_session_by_id(id):
    session = hdb.get_session(id)
    return jsonify(hike.to_list(session))

@app.route('/sessions/<id>/delete')
def delete_session(id):
    hdb.delete(id)
    print(f'DELETED SESSION WITH ID: {id}')
    return Response(status=202)
    
@app.route('/sessions/<id>/map')
def get_session_map(id):
    session = hdb.get_session(id)
    coords = hdb.get_route_points(id)  # new db method needed
    return render_template('map.html', session=session, coords=coords)
    
@app.route('/sessions/<id>/coords')  # this is what the JavaScript fetch() calls
def get_session_coords(id):
    coords = hdb.get_route_points(id)
    return jsonify([list(row) for row in coords])

if __name__ == "__main__":
    app.run('0.0.0.0', debug=True)
